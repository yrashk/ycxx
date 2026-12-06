// The hosted CPU team and integer reduction ABI (docs/design/openmp-cpu.md).
#include "../../resources/linux/include/omp.h"
#include <ctype.h>
#include <limits.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

extern "C" {
using Worker = int(void* environment, unsigned rank, unsigned team_size) noexcept;
}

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
};

struct Team {
  void* environment;
  Worker* worker;
  unsigned size;
  int level;
  int active_level;
  pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
  pthread_cond_t formation = PTHREAD_COND_INITIALIZER;
  bool formed = false;
  bool cancelled = false;
};

struct Participant {
  pthread_t thread;
  Team* team;
  unsigned rank;
  int partial;
  Controls controls;
};

thread_local Participant* current_participant;
thread_local Controls initial_task;
pthread_once_t environment_once = PTHREAD_ONCE_INIT;
Controls environment_controls;

[[noreturn]] void fail(const char* operation) noexcept {
  fprintf(stderr, "ycxx OpenMP: %s failed\n", operation);
  abort();
}

void check(int result, const char* operation) noexcept {
  if (result != 0) fail(operation);
}

const char* parse_number(const char* text, long& number) noexcept {
  char* end;
  number = strtol(text, &end, 10);
  if (text == end) return nullptr;
  while (isspace(static_cast<unsigned char>(*end))) ++end;
  return end;
}

ThreadRequests read_thread_requests() noexcept {
  const long processors = sysconf(_SC_NPROCESSORS_ONLN);
  const unsigned fallback = processors > 0 && processors <= INT_MAX ? static_cast<unsigned>(processors) : 1u;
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

extern "C" {
static void read_environment_controls() noexcept {
  const ThreadRequests threads = read_thread_requests();
  int max_active_level = threads.tail_size ? INT_MAX : 1;
  if (const char* setting = getenv("OMP_MAX_ACTIVE_LEVELS")) {
    long number;
    const char* end = parse_number(setting, number);
    if (end && *end == '\0' && number >= 0 && number <= INT_MAX)
      max_active_level = static_cast<int>(number);
  }
  environment_controls = {threads, max_active_level};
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
  const unsigned size = active_level >= parent.max_active_level ? 1u
                           : requested != 0 ? requested : parent.threads.first;
  const Controls child{parent.threads.nested(), parent.max_active_level};
  Team team{.environment = environment, .worker = worker, .size = size,
            .level = omp_get_level() + 1, .active_level = active_level + (size > 1)};
  auto* participants = static_cast<Participant*>(calloc(team.size, sizeof(Participant)));
  if (!participants) fail("allocating the team");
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
  if (complete && original) {
    int sum = *original;
    for (unsigned rank = 0; rank < team.size; ++rank) sum += participants[rank].partial;
    *original = sum;
  }
  check(pthread_cond_destroy(&team.formation), "destroying the team condition variable");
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

extern "C" void __ycxx_omp_parallel_v1(void* environment, Worker* worker, unsigned requested) noexcept {
  run_team(environment, worker, requested, nullptr);
}

extern "C" void __ycxx_omp_parallel_reduce_add_int_v1(void* environment, Worker* worker,
                                                      int* original) noexcept {
  run_team(environment, worker, 0, original);
}
