// The hosted CPU team and integer reduction ABI (docs/design/openmp-cpu.md).
#include "../../resources/linux/include/omp.h"
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <pthread.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>

extern "C" {
using Worker = int(void* environment, unsigned rank, unsigned team_size) noexcept;
}

struct __ycxx_omp_simple_lock {
  pthread_mutex_t mutex;
};

struct __ycxx_omp_nest_lock {
  pthread_mutex_t mutex;
  pthread_cond_t available;
  const void* owner;
  int count;
  bool thread_owner;
};

namespace {

struct ThreadRequests {
  unsigned first;
  const unsigned* tail;
  size_t tail_size;

  ThreadRequests nested() const noexcept {
    if (tail_size == 0) return *this;
    return {*tail, tail + 1, tail_size - 1};
  }
};

struct Controls {
  ThreadRequests threads;
  int max_active_level;
  unsigned thread_limit;
  bool dynamic;
};

struct Taskgroup {
  Taskgroup* parent;
  size_t unfinished = 0;
  int* reduction_original = nullptr;
  int reduction_sum = 0;
};

struct Dependences {
  void** locations = nullptr;
  size_t reads = 0;
  size_t mutex_begin = 0;
  size_t count = 0;
};

struct Task {
  Controls controls;
  Task* parent = nullptr;
  Taskgroup* group = nullptr;
  Task* next = nullptr;
  Task* earlier_sibling = nullptr;
  Task* later_sibling = nullptr;
  Task* last_child = nullptr;
  Worker* worker = nullptr;
  void* environment = nullptr;
  Dependences dependences{};
  int* reduction_copy = nullptr;
  int* reduction_sum = nullptr;
  bool final = false;
  bool explicit_context = false;
  bool running = false;
  size_t children = 0;
  size_t references = 1;
};

struct NamedCritical {
  pthread_mutex_t mutex;
  char* name;
  NamedCritical* next;
};

struct ContentionGroup {
  pthread_mutex_t mutex;
  unsigned busy;
  pthread_mutex_t unnamed_critical;
  NamedCritical* named_critical;
};

struct Participant;

struct LeagueTeam {
  unsigned number;
  unsigned count;
  ContentionGroup* group;
  unsigned worker_limit;
};

struct Team {
  void* environment;
  Worker* worker;
  unsigned size;
  int level;
  int active_level;
  ContentionGroup* group;
  const LeagueTeam* league;
  Participant* participants = nullptr;
  void* copyprivate_source = nullptr;
  pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
  pthread_cond_t changed = PTHREAD_COND_INITIALIZER;
  Task* first_task = nullptr;
  Task* last_task = nullptr;
  size_t unfinished = 0;
  size_t barrier_generation = 0;
  unsigned barrier_arrivals = 0;
  bool formed = false;
  bool cancelled = false;
};

struct OrderedLoop {
  ptrdiff_t count;
  ptrdiff_t next;
};

struct Participant {
  pthread_t thread;
  Team* team;
  unsigned rank;
  int partial;
  void* reduction_original;
  Task implicit_task;
  OrderedLoop* ordered_loop;
  ptrdiff_t ordered_iteration;
  bool ordered_complete;
};

thread_local Participant* current_participant;
thread_local Task* current_task;
thread_local Taskgroup* current_taskgroup;
thread_local Controls initial_task;
thread_local unsigned char thread_lock_identity;
thread_local const LeagueTeam* current_league;
pthread_key_t group_key;
pthread_once_t group_key_once = PTHREAD_ONCE_INIT;
pthread_once_t environment_once = PTHREAD_ONCE_INIT;
Controls environment_controls;
unsigned online_threads;
int num_teams_setting;

[[noreturn]] void fail(const char* operation) noexcept {
  fprintf(stderr, "ycxx OpenMP: %s failed\n", operation);
  abort();
}

void check(int result, const char* operation) noexcept {
  if (result != 0) fail(operation);
}

double seconds(const timespec& time) noexcept {
  return static_cast<double>(time.tv_sec) + static_cast<double>(time.tv_nsec) * 1e-9;
}

pthread_mutex_t* simple_mutex(omp_lock_t* lock) noexcept {
  return &(*lock)->mutex;
}

const void* nest_lock_owner(const __ycxx_omp_nest_lock& lock) noexcept {
  if (lock.thread_owner) return &thread_lock_identity;
  if (current_task) return current_task;
  return &initial_task;
}

void init_nest_lock(omp_nest_lock_t* lock, bool thread_owner) noexcept {
  auto* handle = static_cast<omp_nest_lock_t>(malloc(sizeof(__ycxx_omp_nest_lock)));
  if (!handle) fail("allocating a nestable lock");
  check(pthread_mutex_init(&handle->mutex, nullptr), "initializing a nestable lock mutex");
  check(pthread_cond_init(&handle->available, nullptr), "initializing a nestable lock condition");
  handle->owner = nullptr;
  handle->count = 0;
  handle->thread_owner = thread_owner;
  *lock = handle;
}

bool owns_or_free(const __ycxx_omp_nest_lock& lock, const void* owner) noexcept {
  return !lock.owner || lock.owner == owner;
}

int acquire_nest_lock(__ycxx_omp_nest_lock& lock, bool blocking) noexcept {
  const auto* owner = nest_lock_owner(lock);
  check(pthread_mutex_lock(&lock.mutex), "locking nestable lock state");
  if (blocking) {
    while (!owns_or_free(lock, owner))
      check(pthread_cond_wait(&lock.available, &lock.mutex), "waiting for a nestable lock");
  }
  int count = 0;
  if (owns_or_free(lock, owner)) {
    if (lock.count == INT_MAX) fail("incrementing a nestable lock above the supported depth");
    lock.owner = owner;
    count = ++lock.count;
  }
  check(pthread_mutex_unlock(&lock.mutex), "unlocking nestable lock state");
  return count;
}

void destroy_group(void* value) noexcept {
  auto* group = static_cast<ContentionGroup*>(value);
  while (auto* lock = group->named_critical) {
    group->named_critical = lock->next;
    check(pthread_mutex_destroy(&lock->mutex), "destroying a named critical mutex");
    free(lock->name);
    free(lock);
  }
  check(pthread_mutex_destroy(&group->unnamed_critical), "destroying the unnamed critical mutex");
  check(pthread_mutex_destroy(&group->mutex), "destroying the contention group mutex");
  free(group);
}

void create_group_key() noexcept {
  check(pthread_key_create(&group_key, destroy_group), "creating the contention group key");
}

ContentionGroup* create_group() noexcept {
  auto* group = static_cast<ContentionGroup*>(malloc(sizeof(ContentionGroup)));
  if (!group) fail("allocating the contention group");
  check(pthread_mutex_init(&group->mutex, nullptr), "creating the contention group mutex");
  check(pthread_mutex_init(&group->unnamed_critical, nullptr), "creating the unnamed critical mutex");
  group->busy = 1;
  group->named_critical = nullptr;
  return group;
}

ContentionGroup& current_group() noexcept {
  if (current_participant) return *current_participant->team->group;
  if (current_league) return *current_league->group;
  check(pthread_once(&group_key_once, create_group_key), "initializing the contention group key");
  if (auto* group = static_cast<ContentionGroup*>(pthread_getspecific(group_key))) return *group;
  auto* group = create_group();
  check(pthread_setspecific(group_key, group), "assigning the contention group");
  return *group;
}

pthread_mutex_t& critical_mutex(ContentionGroup& group, const char* name) noexcept {
  if (!name) return group.unnamed_critical;
  check(pthread_mutex_lock(&group.mutex), "locking the contention group");
  auto* lock = group.named_critical;
  while (lock && strcmp(lock->name, name) != 0) lock = lock->next;
  if (!lock) {
    lock = static_cast<NamedCritical*>(malloc(sizeof(NamedCritical)));
    if (!lock) fail("allocating a named critical mutex");
    lock->name = strdup(name);
    if (!lock->name) fail("copying a critical name");
    check(pthread_mutex_init(&lock->mutex, nullptr), "creating a named critical mutex");
    lock->next = group.named_critical;
    group.named_critical = lock;
  }
  check(pthread_mutex_unlock(&group.mutex), "unlocking the contention group");
  return lock->mutex;
}

const char* parse_number(const char* text, long& number) noexcept {
  char* end;
  number = strtol(text, &end, 10);
  if (text == end) return nullptr;
  while (isspace(static_cast<unsigned char>(*end))) ++end;
  return end;
}

ThreadRequests read_thread_requests(unsigned fallback) noexcept {
  const char* setting = getenv("OMP_NUM_THREADS");
  if (!setting) return {fallback, nullptr, 0};

  size_t tail_size = 0;
  for (const char* pos = setting; *pos; ++pos)
    if (*pos == ',') ++tail_size;
  auto* tail = tail_size ? static_cast<unsigned*>(calloc(tail_size, sizeof(unsigned))) : nullptr;
  if (tail_size && !tail) fail("allocating thread requests");

  unsigned first = 0;
  for (size_t index = 0;; ++index) {
    long number;
    const char* end = parse_number(setting, number);
    if (!end || number <= 0 || number > INT_MAX || *end != (index == tail_size ? '\0' : ',')) {
      free(tail);
      return {fallback, nullptr, 0};
    }
    if (index == 0) first = static_cast<unsigned>(number);
    else tail[index - 1] = static_cast<unsigned>(number);
    if (index == tail_size) return {first, tail, tail_size};
    setting = end + 1;
  }
}

int environment_number(const char* name, int minimum, int fallback) noexcept {
  if (const char* setting = getenv(name)) {
    long number;
    const char* end = parse_number(setting, number);
    if (end && *end == '\0' && number >= minimum && number <= INT_MAX)
      return static_cast<int>(number);
  }
  return fallback;
}

extern "C" {
static void read_environment_controls() noexcept {
  const long processors = sysconf(_SC_NPROCESSORS_ONLN);
  online_threads = processors > 0 && processors <= INT_MAX ? static_cast<unsigned>(processors) : 1u;
  const ThreadRequests threads = read_thread_requests(online_threads);
  const int max_active_level = environment_number("OMP_MAX_ACTIVE_LEVELS", 0, threads.tail_size ? INT_MAX : 1);
  const int thread_limit = environment_number("OMP_THREAD_LIMIT", 1, INT_MAX);
  num_teams_setting = environment_number("OMP_NUM_TEAMS", 1, 0);
  const char* dynamic = getenv("OMP_DYNAMIC");
  environment_controls = {threads, max_active_level, static_cast<unsigned>(thread_limit),
                          dynamic && strcasecmp(dynamic, "true") == 0};
}
}

Controls& current_controls() noexcept {
  if (current_task) return current_task->controls;
  if (initial_task.threads.first == 0) {
    check(pthread_once(&environment_once, read_environment_controls), "initializing team controls");
    initial_task = environment_controls;
  }
  return initial_task;
}

bool is_descendant(const Task& candidate, const Task* ancestor) noexcept {
  for (auto* parent = candidate.parent; parent; parent = parent->parent)
    if (parent == ancestor) return true;
  return false;
}

bool belongs_to(const Task& task, const Taskgroup* group) noexcept {
  for (auto* scope = task.group; scope; scope = scope->parent)
    if (scope == group) return true;
  return false;
}

bool conflicts(const Dependences& earlier, const Dependences& later) noexcept {
  for (size_t i = 0; i < earlier.count; ++i)
    for (size_t j = 0; j < later.count; ++j)
      if ((i >= earlier.reads || j >= later.reads) &&
          (i < earlier.mutex_begin || j < later.mutex_begin) &&
          earlier.locations[i] == later.locations[j]) return true;
  return false;
}

bool holds_matching_mutex(const Task* sibling, const Dependences& dependences) noexcept {
  if (dependences.mutex_begin == dependences.count) return false;
  for (; sibling; sibling = sibling->earlier_sibling) {
    if (!sibling->running) continue;
    const auto& active = sibling->dependences;
    for (size_t i = active.mutex_begin; i < active.count; ++i)
      for (size_t j = dependences.mutex_begin; j < dependences.count; ++j)
        if (active.locations[i] == dependences.locations[j]) return true;
  }
  return false;
}

bool has_predecessor(const Task* earlier, const Dependences& dependences) noexcept {
  if (dependences.count == 0) return false;
  for (; earlier; earlier = earlier->earlier_sibling)
    if (conflicts(earlier->dependences, dependences)) return true;
  return false;
}

Task* take_task(Team& team, const Task* ancestor, const Taskgroup* group = nullptr) noexcept {
  Task* previous = nullptr;
  auto* task = team.first_task;
  while (task && ((ancestor && !is_descendant(*task, ancestor)) || (group && !belongs_to(*task, group)) ||
                  has_predecessor(task->earlier_sibling, task->dependences) ||
                  holds_matching_mutex(task->parent->last_child, task->dependences))) {
    previous = task;
    task = task->next;
  }
  if (!task) return nullptr;
  if (previous) previous->next = task->next;
  else team.first_task = task->next;
  if (team.last_task == task) team.last_task = previous;
  return task;
}

void release_task(Task* task) noexcept {
  // Keep the parent chain alive until the last descendant drops its reference.
  while (task && task->worker && --task->references == 0) {
    auto* parent = task->parent;
    free(task);
    task = parent;
  }
}

void execute_task(Task& task) noexcept {
  auto* previous = current_task;
  auto* previous_taskgroup = current_taskgroup;
  current_task = &task;
  current_taskgroup = task.group;
  task.worker(task.environment, omp_get_thread_num(), omp_get_num_threads());
  current_taskgroup = previous_taskgroup;
  current_task = previous;
}

void run_team_task(Team& team, Task& task) noexcept {
  task.running = true;
  check(pthread_mutex_unlock(&team.mutex), "unlocking the team before executing a task");
  execute_task(task);
  free(task.environment);
  check(pthread_mutex_lock(&team.mutex), "locking the team after executing a task");
  if (task.earlier_sibling) task.earlier_sibling->later_sibling = task.later_sibling;
  if (task.later_sibling) task.later_sibling->earlier_sibling = task.earlier_sibling;
  else task.parent->last_child = task.earlier_sibling;
  free(task.dependences.locations);
  --task.parent->children;
  --team.unfinished;
  for (auto* group = task.group; group; group = group->parent) --group->unfinished;
  release_task(&task);
  check(pthread_cond_broadcast(&team.changed), "publishing completed task");
}

void wait_for_predecessors(Team& team, Task& parent, const Dependences& dependences) noexcept {
  while (has_predecessor(parent.last_child, dependences) || holds_matching_mutex(parent.last_child, dependences)) {
    if (auto* task = take_task(team, &parent)) run_team_task(team, *task);
    else check(pthread_cond_wait(&team.changed, &team.mutex), "waiting for task predecessors");
  }
}

void wait_at_barrier(Team& team) noexcept {
  check(pthread_mutex_lock(&team.mutex), "locking the barrier");
  const auto generation = team.barrier_generation;
  ++team.barrier_arrivals;
  while (team.barrier_generation == generation) {
    if (team.barrier_arrivals == team.size && team.unfinished == 0) {
      team.barrier_arrivals = 0;
      ++team.barrier_generation;
      check(pthread_cond_broadcast(&team.changed), "releasing the barrier");
    } else if (auto* task = take_task(team, nullptr)) {
      // A tied task suspended at a barrier imposes no descendant constraint.
      run_team_task(team, *task);
    } else {
      check(pthread_cond_wait(&team.changed, &team.mutex), "waiting at the team barrier");
    }
  }
  check(pthread_mutex_unlock(&team.mutex), "unlocking the barrier");
}

unsigned reserve_workers(ContentionGroup& group, unsigned requested, unsigned limit) noexcept {
  if (requested == 1) return 1;
  check(pthread_mutex_lock(&group.mutex), "locking the contention group");
  const unsigned available = limit - group.busy + 1;
  const unsigned size = requested < available ? requested : available;
  group.busy += size - 1;
  check(pthread_mutex_unlock(&group.mutex), "unlocking the contention group");
  return size;
}

void release_workers(ContentionGroup& group, unsigned size) noexcept {
  if (size == 1) return;
  check(pthread_mutex_lock(&group.mutex), "locking the contention group");
  group.busy -= size - 1;
  check(pthread_mutex_unlock(&group.mutex), "unlocking the contention group");
}

void enter(Participant& participant) noexcept {
  auto* previous_participant = current_participant;
  auto* previous_task = current_task;
  auto* previous_taskgroup = current_taskgroup;
  const auto* previous_league = current_league;
  current_participant = &participant;
  current_task = &participant.implicit_task;
  current_taskgroup = nullptr;
  Team& team = *participant.team;
  current_league = team.league;
  participant.partial = team.worker(team.environment, participant.rank, team.size);
  wait_at_barrier(team);
  current_taskgroup = previous_taskgroup;
  current_task = previous_task;
  current_participant = previous_participant;
  current_league = previous_league;
}

extern "C" {
static void* thread_entry(void* data) noexcept {
  auto& participant = *static_cast<Participant*>(data);
  Team& team = *participant.team;
  check(pthread_mutex_lock(&team.mutex), "locking the team");
  while (!team.formed) {
    check(pthread_cond_wait(&team.changed, &team.mutex), "waiting for the team");
  }
  const bool cancelled = team.cancelled;
  check(pthread_mutex_unlock(&team.mutex), "unlocking the team");
  if (!cancelled) enter(participant);
  return nullptr;
}
}

struct StrictTeamDiagnostic {
  const char* message = nullptr;
  bool warning = false;
};

void report_strict_team(const StrictTeamDiagnostic& diagnostic, unsigned requested, unsigned size) noexcept {
  const auto* level = diagnostic.warning ? "warning" : "error";
  const auto* message = diagnostic.message;
  fprintf(stderr, "ycxx OpenMP %s: strict num_threads requested %u threads, but the team would have %u%s%s\n",
          level, requested, size, message ? ": " : "", message ? message : "");
  if (!diagnostic.warning) abort();
}

void run_team(void* environment, Worker* worker, unsigned requested, int* original,
              bool clang_compat = false, const StrictTeamDiagnostic* diagnostic = nullptr) noexcept {
  const int active_level = omp_get_active_level();
  const Controls parent = current_controls();
  unsigned size = active_level >= parent.max_active_level ? 1u : requested != 0 ? requested : parent.threads.first;
  if (parent.dynamic && size > online_threads) size = online_threads;
  // Clang preserves final state for an explicit one-thread clause and a global limit of one.
  const bool serial_final = clang_compat && (requested == 1 || parent.thread_limit == 1) &&
                            current_task && current_task->final;
  ContentionGroup& group = current_group();
  auto worker_limit = parent.thread_limit;
  if (current_league && current_league->worker_limit < worker_limit) worker_limit = current_league->worker_limit;
  size = reserve_workers(group, size, worker_limit);
  // Clang diagnoses a shortfall if the resulting region is still active.
  if (diagnostic && size != requested && (!clang_compat || size > 1))
    report_strict_team(*diagnostic, requested, size);
  const Controls child{parent.threads.nested(), parent.max_active_level, parent.thread_limit, parent.dynamic};
  Team team{.environment = environment, .worker = worker, .size = size,
            .level = omp_get_level() + 1, .active_level = active_level + (size > 1), .group = &group,
            .league = current_league};
  auto* participants = static_cast<Participant*>(calloc(team.size, sizeof(Participant)));
  if (!participants) fail("allocating the team");
  team.participants = participants;
  participants[0].team = &team;
  participants[0].implicit_task.controls = child;
  participants[0].implicit_task.final = serial_final;
  // Clang preserves the explicit inquiry in a serialized subregion of an inactive team.
  participants[0].implicit_task.explicit_context =
      clang_compat && current_participant && active_level == 0 && size == 1 && omp_in_explicit_task();
  unsigned started = 1;
  for (; started < team.size; ++started) {
    auto& participant = participants[started];
    participant.team = &team;
    participant.rank = started;
    participant.implicit_task.controls = child;
    if (pthread_create(&participant.thread, nullptr, thread_entry, &participant) != 0) break;
  }

  // Publish the actual team only after all threads are created. A partial launch runs no work.
  const bool complete = started == team.size;
  check(pthread_mutex_lock(&team.mutex), "locking the team");
  team.cancelled = !complete;
  team.formed = true;
  check(pthread_cond_broadcast(&team.changed), "releasing the team");
  check(pthread_mutex_unlock(&team.mutex), "unlocking the team");

  if (complete) enter(participants[0]);
  for (unsigned rank = 1; rank < started; ++rank) {
    check(pthread_join(participants[rank].thread, nullptr), "joining a worker");
  }
  release_workers(group, size);
  if (complete && original) {
    int sum = *original;
    for (unsigned rank = 0; rank < team.size; ++rank) sum += participants[rank].partial;
    *original = sum;
  }
  check(pthread_cond_destroy(&team.changed), "destroying the team condition variable");
  check(pthread_mutex_destroy(&team.mutex), "destroying the team mutex");
  free(participants);
  if (!complete) fail("creating a worker");
}

}  // namespace

extern "C" int omp_get_thread_num() noexcept {
  return current_participant ? static_cast<int>(current_participant->rank) : 0;
}

extern "C" int omp_get_num_threads() noexcept {
  return current_participant ? static_cast<int>(current_participant->team->size) : 1;
}

extern "C" int omp_get_team_num() noexcept {
  return current_league ? static_cast<int>(current_league->number) : 0;
}

extern "C" int omp_get_num_teams() noexcept {
  return current_league ? static_cast<int>(current_league->count) : 1;
}

extern "C" int omp_get_max_teams() noexcept {
  check(pthread_once(&environment_once, read_environment_controls), "initializing team controls");
  return __atomic_load_n(&num_teams_setting, __ATOMIC_RELAXED);
}

extern "C" void omp_set_num_teams(int num_teams) noexcept {
  if (num_teams < 0) return;
  check(pthread_once(&environment_once, read_environment_controls), "initializing team controls");
  __atomic_store_n(&num_teams_setting, num_teams, __ATOMIC_RELAXED);
}

extern "C" int omp_get_level() noexcept {
  return current_participant ? current_participant->team->level : 0;
}

extern "C" int omp_get_active_level() noexcept {
  return current_participant ? current_participant->team->active_level : 0;
}

extern "C" int omp_in_parallel() noexcept {
  return omp_get_active_level() != 0;
}

extern "C" int omp_in_explicit_task() noexcept {
  return current_task && current_task->explicit_context;
}

extern "C" int omp_in_final() noexcept {
  return current_task && current_task->final;
}

extern "C" void omp_set_num_threads(int num_threads) noexcept {
  if (num_threads > 0) current_controls().threads.first = static_cast<unsigned>(num_threads);
}

extern "C" int omp_get_max_threads() noexcept {
  return static_cast<int>(current_controls().threads.first);
}

extern "C" void omp_set_max_active_levels(int max_levels) noexcept {
  if (max_levels < 0) return;
  const int active = omp_get_active_level();
  current_controls().max_active_level = max_levels < active ? active : max_levels;
}

extern "C" int omp_get_max_active_levels() noexcept {
  return current_controls().max_active_level;
}

extern "C" void __ycxx_omp_set_nested_gcc_v1(int nested) noexcept {
  omp_set_max_active_levels(nested ? 255 : 1);
}

extern "C" void __ycxx_omp_set_nested_clang_v1(int nested) noexcept {
  fputs("ycxx OpenMP: omp_set_nested is deprecated, use omp_set_max_active_levels instead.\n", stderr);
  if (!nested) omp_set_max_active_levels(1);
  else if (omp_get_max_active_levels() <= 1) omp_set_max_active_levels(omp_get_supported_active_levels());
}

extern "C" int omp_get_supported_active_levels() noexcept {
  return INT_MAX;
}

extern "C" int omp_get_thread_limit() noexcept {
  return static_cast<int>(current_controls().thread_limit);
}

extern "C" void omp_set_dynamic(int dynamic_threads) noexcept {
  current_controls().dynamic = dynamic_threads != 0;
}

extern "C" int omp_get_dynamic() noexcept {
  return current_controls().dynamic;
}

extern "C" double omp_get_wtime() noexcept {
  timespec time;
  check(clock_gettime(CLOCK_MONOTONIC, &time), "reading the OpenMP wall clock");
  return seconds(time);
}

extern "C" double omp_get_wtick() noexcept {
  timespec resolution;
  check(clock_getres(CLOCK_MONOTONIC, &resolution), "reading the OpenMP clock resolution");
  return seconds(resolution);
}

extern "C" void omp_init_lock(omp_lock_t* lock) noexcept {
  auto* handle = static_cast<omp_lock_t>(malloc(sizeof(__ycxx_omp_simple_lock)));
  if (!handle) fail("allocating a simple lock");
  check(pthread_mutex_init(&handle->mutex, nullptr), "initializing a simple lock");
  *lock = handle;
}

extern "C" void omp_init_lock_with_hint(omp_lock_t* lock, omp_sync_hint_t) noexcept {
  omp_init_lock(lock);
}

extern "C" void omp_destroy_lock(omp_lock_t* lock) noexcept {
  check(pthread_mutex_destroy(simple_mutex(lock)), "destroying a simple lock");
  free(*lock);
  *lock = nullptr;
}

extern "C" void omp_set_lock(omp_lock_t* lock) noexcept {
  check(pthread_mutex_lock(simple_mutex(lock)), "acquiring a simple lock");
}

extern "C" void omp_unset_lock(omp_lock_t* lock) noexcept {
  check(pthread_mutex_unlock(simple_mutex(lock)), "releasing a simple lock");
}

extern "C" int omp_test_lock(omp_lock_t* lock) noexcept {
  const int status = pthread_mutex_trylock(simple_mutex(lock));
  if (status == EBUSY) return 0;
  check(status, "testing a simple lock");
  return 1;
}

extern "C" void omp_init_nest_lock(omp_nest_lock_t* lock) noexcept {
  init_nest_lock(lock, false);
}

extern "C" void omp_init_nest_lock_with_hint(omp_nest_lock_t* lock, omp_sync_hint_t) noexcept {
  init_nest_lock(lock, false);
}

extern "C" void __ycxx_omp_init_nest_lock_clang_v1(omp_nest_lock_t* lock) noexcept {
  init_nest_lock(lock, true);
}

extern "C" void __ycxx_omp_init_nest_lock_hint_clang_v1(omp_nest_lock_t* lock, omp_sync_hint_t) noexcept {
  init_nest_lock(lock, true);
}

extern "C" void omp_destroy_nest_lock(omp_nest_lock_t* lock) noexcept {
  auto* handle = *lock;
  check(pthread_mutex_lock(&handle->mutex), "checking nestable lock destruction");
  if (handle->owner) fail("destroying an owned nestable lock");
  check(pthread_mutex_unlock(&handle->mutex), "releasing nestable lock state before destruction");
  check(pthread_cond_destroy(&handle->available), "destroying a nestable lock condition");
  check(pthread_mutex_destroy(&handle->mutex), "destroying a nestable lock mutex");
  free(handle);
  *lock = nullptr;
}

extern "C" void omp_set_nest_lock(omp_nest_lock_t* lock) noexcept {
  acquire_nest_lock(**lock, true);
}

extern "C" void omp_unset_nest_lock(omp_nest_lock_t* lock) noexcept {
  auto& handle = **lock;
  check(pthread_mutex_lock(&handle.mutex), "locking nestable lock state");
  if (handle.owner != nest_lock_owner(handle)) fail("releasing a nestable lock from another task");
  if (--handle.count == 0) {
    handle.owner = nullptr;
    check(pthread_cond_signal(&handle.available), "waking a nestable lock waiter");
  }
  check(pthread_mutex_unlock(&handle.mutex), "unlocking nestable lock state");
}

extern "C" int omp_test_nest_lock(omp_nest_lock_t* lock) noexcept {
  return acquire_nest_lock(**lock, false);
}

extern "C" void __ycxx_omp_barrier_v1() noexcept {
  if (current_participant) wait_at_barrier(*current_participant->team);
}

extern "C" void* __ycxx_omp_copyprivate_publish_v1(void* sources) noexcept {
  if (!current_participant) return sources;
  auto& team = *current_participant->team;
  if (current_participant->rank == 0) team.copyprivate_source = sources;
  wait_at_barrier(team);
  return team.copyprivate_source;
}

namespace {

Participant& ordered_participant() noexcept {
  if (!current_participant || !current_participant->ordered_loop) fail("finding the binding OpenMP ordered loop");
  return *current_participant;
}

void complete_ordered_iteration(Participant& participant) noexcept {
  auto& loop = *participant.ordered_loop;
  auto& team = *participant.team;
  auto* finished = reinterpret_cast<unsigned char*>(&loop + 1);
  const auto i = participant.ordered_iteration;
  check(pthread_mutex_lock(&team.mutex), "locking the OpenMP ordered loop");
  finished[i / 8] |= static_cast<unsigned char>(1u << (i % 8));
  const auto prior = loop.next;
  while (loop.next < loop.count && (finished[loop.next / 8] & (1u << (loop.next % 8)))) ++loop.next;
  if (loop.next != prior) check(pthread_cond_broadcast(&team.changed), "waking OpenMP ordered iterations");
  check(pthread_mutex_unlock(&team.mutex), "unlocking the OpenMP ordered loop");
  participant.ordered_complete = true;
}

}  // namespace

extern "C" void* __ycxx_omp_ordered_create_v1(ptrdiff_t count) noexcept {
  const auto bytes = static_cast<size_t>(count / 8 + (count % 8 != 0));
  auto* loop = static_cast<OrderedLoop*>(calloc(1, sizeof(OrderedLoop) + bytes));
  if (!loop) fail("allocating OpenMP ordered loop state");
  loop->count = count;
  return loop;
}

extern "C" void __ycxx_omp_ordered_destroy_v1(void* loop) noexcept {
  free(loop);
}

extern "C" void __ycxx_omp_ordered_iteration_v1(void* loop, ptrdiff_t iteration) noexcept {
  auto& participant = *current_participant;
  participant.ordered_loop = static_cast<OrderedLoop*>(loop);
  participant.ordered_iteration = iteration;
  participant.ordered_complete = false;
}

extern "C" void __ycxx_omp_ordered_finish_v1() noexcept {
  auto& participant = ordered_participant();
  if (!participant.ordered_complete) complete_ordered_iteration(participant);
  participant.ordered_loop = nullptr;
}

extern "C" void __ycxx_omp_ordered_enter_v1() noexcept {
  auto& participant = ordered_participant();
  if (participant.ordered_complete) fail("reentering an OpenMP ordered iteration");
  auto& team = *participant.team;
  check(pthread_mutex_lock(&team.mutex), "locking the OpenMP ordered loop");
  while (participant.ordered_loop->next != participant.ordered_iteration)
    check(pthread_cond_wait(&team.changed, &team.mutex), "waiting for the OpenMP ordered iteration");
  check(pthread_mutex_unlock(&team.mutex), "unlocking the OpenMP ordered loop");
}

extern "C" void __ycxx_omp_ordered_leave_v1() noexcept {
  complete_ordered_iteration(ordered_participant());
}

namespace {

Dependences copy_dependences(void* const* reads, size_t read_count, void* const* writes, size_t write_count,
                             void* const* mutexes = nullptr, size_t mutex_count = 0) noexcept {
  constexpr auto max_locations = SIZE_MAX / sizeof(void*);
  if (write_count > max_locations || read_count > max_locations - write_count) fail("sizing task dependences");
  const auto mutex_begin = read_count + write_count;
  if (mutex_count > max_locations - mutex_begin) fail("sizing task mutex dependences");
  const auto count = mutex_begin + mutex_count;
  if (count == 0) return {};
  auto** locations = static_cast<void**>(malloc(count * sizeof(void*)));
  if (!locations) fail("allocating task dependences");
  if (read_count) memcpy(locations, reads, read_count * sizeof(void*));
  if (write_count) memcpy(locations + read_count, writes, write_count * sizeof(void*));
  if (mutex_count) memcpy(locations + mutex_begin, mutexes, mutex_count * sizeof(void*));
  return {locations, read_count, mutex_begin, count};
}

enum class TaskExecution { deferred, immediate };

void submit_task(TaskExecution execution, void* environment, size_t bytes, Worker* worker,
                 void* const* reads, size_t read_count, void* const* writes, size_t write_count,
                 bool requested_final = false, void* const* mutexes = nullptr, size_t mutex_count = 0) noexcept {
  const bool inherited_final = current_task && current_task->final;
  if (inherited_final) execution = TaskExecution::immediate;
  Task submitted{.controls = current_controls(), .parent = current_task, .group = current_taskgroup,
                 .worker = worker, .final = requested_final || inherited_final, .explicit_context = true};
  if (bytes != 0) {
    submitted.environment = malloc(bytes);
    if (!submitted.environment) fail("allocating task captures");
    memcpy(submitted.environment, environment, bytes);
  }
  if (!current_participant) {
    execute_task(submitted);
    free(submitted.environment);
    return;
  }
  auto* task = static_cast<Task*>(malloc(sizeof(Task)));
  if (!task) fail("allocating a task");
  *task = submitted;
  task->dependences = copy_dependences(reads, read_count, writes, write_count, mutexes, mutex_count);
  Team& team = *current_participant->team;
  check(pthread_mutex_lock(&team.mutex), "locking the task queue");
  // The encountering task cannot generate another sibling while its task is waiting.
  if (execution == TaskExecution::immediate) wait_for_predecessors(team, *task->parent, task->dependences);
  task->earlier_sibling = task->parent->last_child;
  if (task->earlier_sibling) task->earlier_sibling->later_sibling = task;
  task->parent->last_child = task;
  ++task->parent->children;
  if (task->parent->worker) ++task->parent->references;
  ++team.unfinished;
  for (auto* group = task->group; group; group = group->parent) ++group->unfinished;
  if (execution == TaskExecution::immediate) {
    run_team_task(team, *task);
  } else {
    if (team.last_task) team.last_task->next = task;
    else team.first_task = task;
    team.last_task = task;
    check(pthread_cond_broadcast(&team.changed), "publishing a new task");
  }
  check(pthread_mutex_unlock(&team.mutex), "unlocking the task queue");
}

}  // namespace

extern "C" void __ycxx_omp_task_submit_v1(void* environment, size_t bytes, Worker* worker) noexcept {
  submit_task(TaskExecution::deferred, environment, bytes, worker, nullptr, 0, nullptr, 0);
}

extern "C" void __ycxx_omp_task_submit_depend_v1(void* environment, size_t bytes, Worker* worker, void** reads,
                                                size_t read_count, void** writes, size_t write_count) noexcept {
  submit_task(TaskExecution::deferred, environment, bytes, worker, reads, read_count, writes, write_count);
}

extern "C" void __ycxx_omp_task_execute_v1(void* environment, size_t bytes, Worker* worker) noexcept {
  submit_task(TaskExecution::immediate, environment, bytes, worker, nullptr, 0, nullptr, 0);
}

extern "C" void __ycxx_omp_task_execute_depend_v1(void* environment, size_t bytes, Worker* worker, void** reads,
                                                 size_t read_count, void** writes, size_t write_count) noexcept {
  submit_task(TaskExecution::immediate, environment, bytes, worker, reads, read_count, writes, write_count);
}

extern "C" void __ycxx_omp_task_submit_final_v1(void* environment, size_t bytes, Worker* worker, void** reads,
                                               size_t read_count, void** writes, size_t write_count,
                                               bool requested_final, bool immediate) noexcept {
  submit_task(immediate ? TaskExecution::immediate : TaskExecution::deferred,
              environment, bytes, worker, reads, read_count, writes, write_count, requested_final);
}

extern "C" void __ycxx_omp_task_submit_mutex_v1(void* environment, size_t bytes, Worker* worker, void** reads,
                                               size_t read_count, void** writes, size_t write_count,
                                               void** mutexes, size_t mutex_count, bool requested_final,
                                               bool immediate) noexcept {
  submit_task(immediate ? TaskExecution::immediate : TaskExecution::deferred, environment, bytes, worker,
              reads, read_count, writes, write_count, requested_final, mutexes, mutex_count);
}

extern "C" void __ycxx_omp_taskwait_v1() noexcept {
  if (!current_participant) return;
  Team& team = *current_participant->team;
  Task* parent = current_task;
  check(pthread_mutex_lock(&team.mutex), "locking the team for taskwait");
  while (parent->children != 0) {
    if (auto* task = take_task(team, parent)) {
      // Every other tied task suspended outside a barrier is also an ancestor of parent.
      run_team_task(team, *task);
    } else {
      check(pthread_cond_wait(&team.changed, &team.mutex), "waiting for child tasks");
    }
  }
  check(pthread_mutex_unlock(&team.mutex), "unlocking the team after taskwait");
}

extern "C" void __ycxx_omp_taskwait_depend_v1(void** reads, size_t read_count, void** writes,
                                              size_t write_count) noexcept {
  if (!current_participant) return;
  const auto dependences = copy_dependences(reads, read_count, writes, write_count);
  Team& team = *current_participant->team;
  Task* parent = current_task;
  check(pthread_mutex_lock(&team.mutex), "locking the team for taskwait depend");
  // The included empty task has no successors before its encountering task resumes.
  // Match its predecessors directly in the parent's pending-child list.
  wait_for_predecessors(team, *parent, dependences);
  check(pthread_mutex_unlock(&team.mutex), "unlocking the team after taskwait depend");
  free(dependences.locations);
}

extern "C" void __ycxx_omp_taskyield_v1() noexcept {
  if (!current_participant) return;
  Team& team = *current_participant->team;
  check(pthread_mutex_lock(&team.mutex), "locking the team for taskyield");
  if (auto* task = take_task(team, current_task)) run_team_task(team, *task);
  check(pthread_mutex_unlock(&team.mutex), "unlocking the team after taskyield");
}

namespace {

Taskgroup* begin_taskgroup(int* reduction_original) noexcept {
  auto* group = static_cast<Taskgroup*>(malloc(sizeof(Taskgroup)));
  if (!group) fail("allocating a taskgroup");
  *group = {.parent = current_taskgroup, .reduction_original = reduction_original};
  current_taskgroup = group;
  return group;
}

}  // namespace

extern "C" void* __ycxx_omp_taskgroup_begin_v1() noexcept {
  return begin_taskgroup(nullptr);
}

extern "C" void* __ycxx_omp_taskgroup_begin_add_int_v1(int* original) noexcept {
  return begin_taskgroup(original);
}

extern "C" int* __ycxx_omp_task_reduction_find_int_v1(int* item) noexcept {
  int* corresponding_sum = nullptr;
  for (auto* task = current_task; task; task = task->parent) {
    if (task->reduction_copy != item) continue;
    corresponding_sum = task->reduction_sum;
    break;
  }
  for (auto* group = current_taskgroup; group; group = group->parent) {
    if (group->reduction_original == item || &group->reduction_sum == corresponding_sum) return &group->reduction_sum;
  }
  fail("finding the enclosing OpenMP integer task reduction");
}

extern "C" void __ycxx_omp_task_reduction_bind_int_v1(int* copy, int* sum) noexcept {
  current_task->reduction_copy = copy;
  current_task->reduction_sum = sum;
}

extern "C" void __ycxx_omp_taskgroup_end_v1(void* handle) noexcept {
  auto* group = static_cast<Taskgroup*>(handle);
  if (current_participant) {
    Team& team = *current_participant->team;
    check(pthread_mutex_lock(&team.mutex), "locking the team for taskgroup");
    while (group->unfinished != 0) {
      auto* task = take_task(team, current_task, group);
      // A task in the group can depend on an earlier sibling generated outside it.
      if (!task) task = take_task(team, current_task);
      if (task) run_team_task(team, *task);
      else check(pthread_cond_wait(&team.changed, &team.mutex), "waiting for taskgroup tasks");
    }
    check(pthread_mutex_unlock(&team.mutex), "unlocking the team after taskgroup");
  }
  if (group->reduction_original) *group->reduction_original += group->reduction_sum;
  current_taskgroup = group->parent;
  free(group);
}

namespace {

template <class T>
void finish_worksharing_reduction(T* original, T partial, T (*combine)(T, T) noexcept) noexcept {
  auto* participant = current_participant;
  if (!participant) {
    *original = combine(*original, partial);
    return;
  }

  const Team& team = *participant->team;
  // All supported result types fit in the integer slot, including every unsigned bit pattern.
  participant->partial = static_cast<int>(partial);
  participant->reduction_original = original;
  __ycxx_omp_barrier_v1();
  if (participant->rank == 0) {
    T result = static_cast<T>(team.participants[0].partial);
    bool shared = true;
    for (unsigned rank = 1; rank < team.size; ++rank) {
      result = combine(result, static_cast<T>(team.participants[rank].partial));
      shared &= team.participants[rank].reduction_original == original;
    }
    if (shared) {
      *original = combine(*original, result);
    } else {
      for (unsigned rank = 0; rank < team.size; ++rank) {
        auto* item = static_cast<T*>(team.participants[rank].reduction_original);
        *item = combine(*item, result);
      }
    }
  }
  __ycxx_omp_barrier_v1();
}

}  // namespace

extern "C" void __ycxx_omp_scope_add_int_v1(int* original, int partial) noexcept {
  __atomic_fetch_add(original, partial, __ATOMIC_RELAXED);
}

extern "C" void __ycxx_omp_scope_add_float_v1(float* original, float partial) noexcept {
  float observed;
  __atomic_load(original, &observed, __ATOMIC_RELAXED);
  float next;
  do {
    next = observed + partial;
  } while (!__atomic_compare_exchange(original, &observed, &next, true, __ATOMIC_RELAXED, __ATOMIC_RELAXED));
}

extern "C" void __ycxx_omp_for_reduce_add_int_v1(int* original, int partial) noexcept {
  finish_worksharing_reduction<int>(original, partial, [](int left, int right) noexcept { return left + right; });
}

extern "C" void __ycxx_omp_for_reduce_multiply_int_v1(int* original, int partial) noexcept {
  finish_worksharing_reduction<int>(original, partial, [](int left, int right) noexcept { return left * right; });
}

extern "C" void __ycxx_omp_for_reduce_minimum_int_v1(int* original, int partial) noexcept {
  finish_worksharing_reduction<int>(original, partial, [](int left, int right) noexcept { return left < right ? left : right; });
}

extern "C" void __ycxx_omp_for_reduce_maximum_int_v1(int* original, int partial) noexcept {
  finish_worksharing_reduction<int>(original, partial, [](int left, int right) noexcept { return left > right ? left : right; });
}

extern "C" void __ycxx_omp_for_reduce_bit_and_uint_v1(unsigned* original, unsigned partial) noexcept {
  finish_worksharing_reduction<unsigned>(original, partial,
      [](unsigned left, unsigned right) noexcept { return left & right; });
}

extern "C" void __ycxx_omp_for_reduce_bit_or_uint_v1(unsigned* original, unsigned partial) noexcept {
  finish_worksharing_reduction<unsigned>(original, partial,
      [](unsigned left, unsigned right) noexcept { return left | right; });
}

extern "C" void __ycxx_omp_for_reduce_bit_xor_uint_v1(unsigned* original, unsigned partial) noexcept {
  finish_worksharing_reduction<unsigned>(original, partial,
      [](unsigned left, unsigned right) noexcept { return left ^ right; });
}

extern "C" void __ycxx_omp_for_reduce_logical_and_char_v1(char* original, char partial, bool combine_original) noexcept {
  if (combine_original)
    finish_worksharing_reduction<char>(original, partial,
        [](char left, char right) noexcept -> char { return left && right; });
  else
    __ycxx_omp_barrier_v1();
}

extern "C" void __ycxx_omp_for_reduce_logical_or_char_v1(char* original, char partial, bool combine_original) noexcept {
  if (combine_original)
    finish_worksharing_reduction<char>(original, partial,
        [](char left, char right) noexcept -> char { return left || right; });
  else
    __ycxx_omp_barrier_v1();
}

extern "C" void* __ycxx_omp_critical_enter_v1(const char* name) noexcept {
  auto& mutex = critical_mutex(current_group(), name);
  check(pthread_mutex_lock(&mutex), "entering a critical region");
  return &mutex;
}

extern "C" void __ycxx_omp_critical_leave_v1(void* handle) noexcept {
  check(pthread_mutex_unlock(static_cast<pthread_mutex_t*>(handle)), "leaving a critical region");
}

extern "C" void __ycxx_omp_parallel_v1(void* environment, Worker* worker, unsigned requested) noexcept {
  run_team(environment, worker, requested, nullptr);
}

namespace {

void run_league(void* environment, Worker* worker, unsigned requested, unsigned thread_limit,
                bool clang_compat) noexcept {
  if (current_participant || current_league || current_task) fail("entering host teams outside the initial task");
  const auto configured = omp_get_max_teams();
  auto count = requested ? requested : configured > 0 ? static_cast<unsigned>(configured) : 1u;
  auto controls = current_controls();
  const auto available = online_threads < controls.thread_limit ? online_threads : controls.thread_limit;
  if (clang_compat && count > available) count = available;
  if (thread_limit) controls.thread_limit = thread_limit;
  const auto worker_limit = clang_compat ? available / count : controls.thread_limit;
  for (unsigned number = 0; number < count; ++number) {
    const LeagueTeam league{number, count, create_group(), worker_limit};
    Task task{.controls = controls};
    current_league = &league;
    current_task = &task;
    worker(environment, 0, 1);
    current_task = nullptr;
    current_league = nullptr;
    destroy_group(league.group);
  }
}

}  // namespace

extern "C" void __ycxx_omp_teams_v1(void* environment, Worker* worker, unsigned requested,
                                    unsigned thread_limit) noexcept {
  run_league(environment, worker, requested, thread_limit, false);
}

extern "C" void __ycxx_omp_teams_clang_v1(void* environment, Worker* worker, unsigned requested,
                                          unsigned thread_limit) noexcept {
  run_league(environment, worker, requested, thread_limit, true);
}

extern "C" void __ycxx_omp_parallel_clang_v1(void* environment, Worker* worker, unsigned requested) noexcept {
  run_team(environment, worker, requested, nullptr, true);
}

static void run_clang_if_team(void* environment, Worker* worker, unsigned requested, bool enabled,
                              const StrictTeamDiagnostic* diagnostic = nullptr) noexcept {
  if (!enabled && current_league) {
    const auto* previous = current_league;
    auto serialized = *previous;
    serialized.number = 0;
    current_league = &serialized;
    run_team(environment, worker, 1, nullptr, true);
    current_league = previous;
    return;
  }
  run_team(environment, worker, enabled ? requested : 1, nullptr, true, enabled ? diagnostic : nullptr);
}

extern "C" void __ycxx_omp_parallel_if_clang_v1(void* environment, Worker* worker, unsigned requested,
                                                 bool enabled) noexcept {
  run_clang_if_team(environment, worker, requested, enabled);
}

extern "C" void __ycxx_omp_parallel_diagnostic_v1(void* environment, Worker* worker, unsigned requested,
                                                 bool enabled, const char* message, bool warning) noexcept {
  const StrictTeamDiagnostic diagnostic{message, warning};
  run_team(environment, worker, enabled ? requested : 1, nullptr, false, enabled ? &diagnostic : nullptr);
}

extern "C" void __ycxx_omp_parallel_diagnostic_clang_v1(void* environment, Worker* worker, unsigned requested,
                                                       bool enabled, const char* message, bool warning) noexcept {
  const StrictTeamDiagnostic diagnostic{message, warning};
  if (!enabled && requested != 1) report_strict_team(diagnostic, requested, 1);
  run_clang_if_team(environment, worker, requested, enabled, &diagnostic);
}

extern "C" void __ycxx_omp_parallel_strict_v1(void* environment, Worker* worker, unsigned requested,
                                             bool enabled) noexcept {
  __ycxx_omp_parallel_diagnostic_v1(environment, worker, requested, enabled, nullptr, false);
}

extern "C" void __ycxx_omp_parallel_strict_clang_v1(void* environment, Worker* worker, unsigned requested,
                                                   bool enabled) noexcept {
  __ycxx_omp_parallel_diagnostic_clang_v1(environment, worker, requested, enabled, nullptr, false);
}

extern "C" void __ycxx_omp_parallel_reduce_add_int_v1(void* environment, Worker* worker,
                                                      int* original) noexcept {
  run_team(environment, worker, 0, original);
}

extern "C" void __ycxx_omp_parallel_reduce_add_int_clang_v1(void* environment, Worker* worker, int* original) noexcept {
  run_team(environment, worker, 0, original, true);
}
