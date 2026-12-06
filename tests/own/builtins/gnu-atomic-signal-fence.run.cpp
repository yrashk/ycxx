// CHECKS: flag value guarded
#include "../coverage-checks.h"
// GNU __atomic_signal_fence with each memory order, written and computed ([atomics.fences]/7;
// docs/EXTENSIONS.md). It orders the thread's memory accesses against a signal handler on the
// same thread and needs no instruction. libycxx's atomic_signal_fence calls it (`atomic.hpp`).
// EXIT: 0
static_assert(__has_builtin(__atomic_signal_fence) && __has_builtin(__atomic_thread_fence));

volatile int flag;
int value;

void publish(int order) {
  value = 42;
  __atomic_signal_fence(order);
  flag = 1;
}

constexpr int guarded(int x) {
  if !consteval {
    __atomic_signal_fence(__ATOMIC_SEQ_CST);
  }
  return x + 1;
}
static_assert(guarded(1) == 2);

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  __atomic_signal_fence(__ATOMIC_RELAXED);
  __atomic_signal_fence(__ATOMIC_CONSUME);
  __atomic_signal_fence(__ATOMIC_ACQUIRE);
  __atomic_signal_fence(__ATOMIC_RELEASE);
  __atomic_signal_fence(__ATOMIC_ACQ_REL);
  __atomic_signal_fence(__ATOMIC_SEQ_CST);
  int order = __ATOMIC_SEQ_CST;
  publish(order);
  __atomic_thread_fence(__ATOMIC_SEQ_CST);
  checks.check("flag", bool(flag == 1));
  checks.check("value", bool(value == 42));
  checks.check("guarded", bool(guarded(2) == 3));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
