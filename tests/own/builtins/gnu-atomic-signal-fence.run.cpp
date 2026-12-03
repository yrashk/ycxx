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

int main() {
  __atomic_signal_fence(__ATOMIC_RELAXED);
  __atomic_signal_fence(__ATOMIC_CONSUME);
  __atomic_signal_fence(__ATOMIC_ACQUIRE);
  __atomic_signal_fence(__ATOMIC_RELEASE);
  __atomic_signal_fence(__ATOMIC_ACQ_REL);
  __atomic_signal_fence(__ATOMIC_SEQ_CST);
  int order = __ATOMIC_SEQ_CST;
  publish(order);
  __atomic_thread_fence(__ATOMIC_SEQ_CST);
  return flag == 1 && value == 42 && guarded(2) == 3 ? 0 : 1;
}
