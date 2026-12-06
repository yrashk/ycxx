// Throwing from the mandatory catch parameter copy calls std::terminate ([except.throw],
// [except.terminate]). The base handler has a different type from the exception object.
// The default argument temporary is still alive because termination starts without unwinding
// the handler frame.
// EXIT: 42
// CHECKS: handler-copy-started temporary-still-live copy-throw-terminates
// EXIT-CHECK: copy-throw-terminates
// REQUIRES: linux
// PARITY: #1930

// Both Linux targets use SIGABRT 6 and int for sig_atomic_t.
extern "C" void _Exit(int);
extern "C" void (*signal(int, void (*)(int)))(int);
#ifdef YCXX_TEST_REPORT_CHECKS
extern "C" long write(int, const void*, unsigned long);
#endif
constexpr int sigabrt = 6;
volatile int copying;
volatile int guard_state;

struct Guard {
  Guard() noexcept { guard_state = 1; }
  ~Guard() noexcept { guard_state = 2; }
};

struct Base {
  Base() noexcept {}
  Base(const Base&, const Guard& = Guard{}) {
    copying = 1;
    throw 19;
  }
};
struct Derived : Base {};

void raise() { throw Derived{}; }

int handle() {
  try {
    raise();
  } catch (Base) {
    return 1;
  }
  return 2;
}

extern "C" void aborted(int) {
  const bool started = copying == 1;
  const bool live = guard_state == 1;
#ifdef YCXX_TEST_REPORT_CHECKS
  constexpr char copy_pass[] = "YCXX-CHECK handler-copy-started PASS\n";
  constexpr char copy_fail[] = "YCXX-CHECK handler-copy-started FAIL\n";
  constexpr char live_pass[] = "YCXX-CHECK temporary-still-live PASS\n";
  constexpr char live_fail[] = "YCXX-CHECK temporary-still-live FAIL\n";
  if (started) write(1, copy_pass, sizeof(copy_pass) - 1);
  else write(1, copy_fail, sizeof(copy_fail) - 1);
  if (live) write(1, live_pass, sizeof(live_pass) - 1);
  else write(1, live_fail, sizeof(live_fail) - 1);
  _Exit(42);
#else
  if (!started) _Exit(4);
  _Exit(live ? 42 : 5);
#endif
}

int main() {
  signal(sigabrt, aborted);
  try {
    return handle();
  } catch (...) {
    return 3;
  }
}
