// The hosted CPU team and integer reduction ABI (docs/design/openmp-cpu.md).
#include "../../resources/linux/include/omp.h"
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <pthread.h>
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

struct Team {
  void* environment;
  Worker* worker;
  unsigned size;
  int level;
  int active_level;
  ContentionGroup* group;
  Participant* participants = nullptr;
  pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
  pthread_cond_t formation = PTHREAD_COND_INITIALIZER;
  pthread_barrier_t barrier{};
  bool formed = false;
  bool cancelled = false;
};

struct Participant {
  pthread_t thread;
  Team* team;
  unsigned rank;
  int partial;
  int* reduction_original;
  Controls controls;
};

thread_local Participant* current_participant;
thread_local Controls initial_task;
pthread_key_t group_key;
pthread_once_t group_key_once = PTHREAD_ONCE_INIT;
pthread_once_t environment_once = PTHREAD_ONCE_INIT;
Controls environment_controls;
unsigned online_threads;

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

ContentionGroup& current_group() noexcept {
  if (current_participant) return *current_participant->team->group;
  check(pthread_once(&group_key_once, create_group_key), "initializing the contention group key");
  if (auto* group = static_cast<ContentionGroup*>(pthread_getspecific(group_key))) return *group;
  auto* group = static_cast<ContentionGroup*>(malloc(sizeof(ContentionGroup)));
  if (!group) fail("allocating the contention group");
  check(pthread_mutex_init(&group->mutex, nullptr), "creating the contention group mutex");
  check(pthread_mutex_init(&group->unnamed_critical, nullptr), "creating the unnamed critical mutex");
  group->busy = 1;
  group->named_critical = nullptr;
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
  const char* dynamic = getenv("OMP_DYNAMIC");
  environment_controls = {threads, max_active_level, static_cast<unsigned>(thread_limit),
                          dynamic && strcasecmp(dynamic, "true") == 0};
}
}

Controls& current_controls() noexcept {
  if (current_participant) return current_participant->controls;
  if (initial_task.threads.first == 0) {
    check(pthread_once(&environment_once, read_environment_controls), "initializing team controls");
    initial_task = environment_controls;
  }
  return initial_task;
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
  auto* previous = current_participant;
  current_participant = &participant;
  const Team& team = *participant.team;
  participant.partial = team.worker(team.environment, participant.rank, team.size);
  current_participant = previous;
}

extern "C" {
static void* thread_entry(void* data) noexcept {
  auto& participant = *static_cast<Participant*>(data);
  Team& team = *participant.team;
  check(pthread_mutex_lock(&team.mutex), "locking the team");
  while (!team.formed) {
    check(pthread_cond_wait(&team.formation, &team.mutex), "waiting for the team");
  }
  const bool cancelled = team.cancelled;
  check(pthread_mutex_unlock(&team.mutex), "unlocking the team");
  if (!cancelled) enter(participant);
  return nullptr;
}
}

void run_team(void* environment, Worker* worker, unsigned requested, int* original) noexcept {
  const int active_level = omp_get_active_level();
  const Controls parent = current_controls();
  unsigned size = active_level >= parent.max_active_level ? 1u : requested != 0 ? requested : parent.threads.first;
  if (parent.dynamic && size > online_threads) size = online_threads;
  ContentionGroup& group = current_group();
  size = reserve_workers(group, size, parent.thread_limit);
  const Controls child{parent.threads.nested(), parent.max_active_level, parent.thread_limit, parent.dynamic};
  Team team{.environment = environment, .worker = worker, .size = size,
            .level = omp_get_level() + 1, .active_level = active_level + (size > 1), .group = &group};
  if (size > 1) check(pthread_barrier_init(&team.barrier, nullptr, size), "creating the team barrier");
  auto* participants = static_cast<Participant*>(calloc(team.size, sizeof(Participant)));
  if (!participants) fail("allocating the team");
  team.participants = participants;
  participants[0].team = &team;
  participants[0].controls = child;
  unsigned started = 1;
  for (; started < team.size; ++started) {
    auto& participant = participants[started];
    participant.team = &team;
    participant.rank = started;
    participant.controls = child;
    if (pthread_create(&participant.thread, nullptr, thread_entry, &participant) != 0) break;
  }

  // Publish the actual team only after all threads are created. A partial launch runs no work.
  const bool complete = started == team.size;
  check(pthread_mutex_lock(&team.mutex), "locking the team");
  team.cancelled = !complete;
  team.formed = true;
  check(pthread_cond_broadcast(&team.formation), "releasing the team");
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
  check(pthread_cond_destroy(&team.formation), "destroying the team condition variable");
  check(pthread_mutex_destroy(&team.mutex), "destroying the team mutex");
  if (size > 1) check(pthread_barrier_destroy(&team.barrier), "destroying the team barrier");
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

extern "C" int omp_get_level() noexcept {
  return current_participant ? current_participant->team->level : 0;
}

extern "C" int omp_get_active_level() noexcept {
  return current_participant ? current_participant->team->active_level : 0;
}

extern "C" int omp_in_parallel() noexcept {
  return omp_get_active_level() != 0;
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

extern "C" void __ycxx_omp_barrier_v1() noexcept {
  if (!current_participant || current_participant->team->size == 1) return;
  const int status = pthread_barrier_wait(&current_participant->team->barrier);
  if (status != PTHREAD_BARRIER_SERIAL_THREAD) check(status, "waiting at the team barrier");
}

extern "C" void __ycxx_omp_for_reduce_add_int_v1(int* original, int partial) noexcept {
  auto* participant = current_participant;
  if (!participant || participant->team->size == 1) {
    *original += partial;
    return;
  }

  const Team& team = *participant->team;
  participant->partial = partial;
  participant->reduction_original = original;
  __ycxx_omp_barrier_v1();
  if (participant->rank == 0) {
    int sum = 0;
    bool shared = true;
    for (unsigned rank = 0; rank < team.size; ++rank) {
      sum += team.participants[rank].partial;
      shared &= team.participants[rank].reduction_original == original;
    }
    if (shared) {
      *original += sum;
    } else {
      for (unsigned rank = 0; rank < team.size; ++rank) *team.participants[rank].reduction_original += sum;
    }
  }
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

extern "C" void __ycxx_omp_parallel_reduce_add_int_v1(void* environment, Worker* worker,
                                                      int* original) noexcept {
  run_team(environment, worker, 0, original);
}
