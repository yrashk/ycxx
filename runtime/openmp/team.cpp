// The initial hosted CPU team and integer reduction ABI (docs/design/openmp-cpu.md).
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

struct Team {
  void* environment;
  Worker* worker;
  unsigned size;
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
};

thread_local const Participant* current_participant;

[[noreturn]] void fail(const char* operation) noexcept {
  fprintf(stderr, "ycxx OpenMP: %s failed\n", operation);
  abort();
}

void check(int result, const char* operation) noexcept {
  if (result != 0) fail(operation);
}

unsigned team_size() noexcept {
  if (current_participant) return 1;
  if (const char* setting = getenv("OMP_NUM_THREADS")) {
    char* end;
    const long count = strtol(setting, &end, 10);
    while (isspace(static_cast<unsigned char>(*end))) ++end;
    if (*end == '\0' && count > 0 && count <= INT_MAX) return static_cast<unsigned>(count);
  }
  const long count = sysconf(_SC_NPROCESSORS_ONLN);
  return count > 0 && count <= INT_MAX ? static_cast<unsigned>(count) : 1u;
}

void enter(Participant& participant) noexcept {
  const auto* previous = current_participant;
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

}  // namespace

extern "C" int omp_get_thread_num() noexcept {
  return current_participant ? static_cast<int>(current_participant->rank) : 0;
}

extern "C" int omp_get_num_threads() noexcept {
  return current_participant ? static_cast<int>(current_participant->team->size) : 1;
}

extern "C" void __ycxx_omp_parallel_reduce_add_int_v1(void* environment, Worker* worker,
                                                      int* original) noexcept {
  Team team{.environment = environment, .worker = worker, .size = team_size()};
  auto* participants = static_cast<Participant*>(calloc(team.size, sizeof(Participant)));
  if (!participants) fail("allocating the team");
  participants[0].team = &team;
  unsigned started = 1;
  for (; started < team.size; ++started) {
    auto& participant = participants[started];
    participant.team = &team;
    participant.rank = started;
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
  if (complete) {
    int sum = *original;
    for (unsigned rank = 0; rank < team.size; ++rank) sum += participants[rank].partial;
    *original = sum;
  }
  check(pthread_cond_destroy(&team.formation), "destroying the team condition variable");
  check(pthread_mutex_destroy(&team.mutex), "destroying the team mutex");
  free(participants);
  if (!complete) fail("creating a worker");
}
