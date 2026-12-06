// [except.spec]/5: in a noexcept function, a try block's class handler takes the exceptions it
// matches, and one it does not match calls std::terminate though a caller has a catch (...)
// handler ([except.terminate]); the abort is observed (#2454).
// EXIT: 42
// CHECKS: matched-class-handler unmatched-terminates
// EXIT-CHECK: unmatched-terminates
// REQUIRES: linux
// PARITY: #1930

// The C library's, declared here so the test reaches no system header (SIGABRT is 6 on both
// Linux targets).
extern "C" void _Exit(int);
extern "C" void (*signal(int, void (*)(int)))(int);
#ifdef YCXX_TEST_REPORT_CHECKS
extern "C" long write(int, const void*, unsigned long);
#endif
constexpr int sigabrt = 6;

struct A {
  int a;
};
struct B {
  int b;
};
struct Counted {
  ~Counted() {}
};
void raise(int which) {
  if (which == 0) throw A{1};
  throw B{2};
}

int guarded(int which) noexcept {
  Counted outside;
  try {
    Counted inside;
    raise(which);
  } catch (A& e) {
    return e.a;
  }
  return 0;
}

extern "C" void aborted(int) { _Exit(42); }

int main() {
  signal(sigabrt, aborted);
  const bool matched = guarded(0) == 1;
#ifdef YCXX_TEST_REPORT_CHECKS
  constexpr char pass[] = "YCXX-CHECK matched-class-handler PASS\n";
  constexpr char fail[] = "YCXX-CHECK matched-class-handler FAIL\n";
  if (matched) write(1, pass, sizeof(pass) - 1);
  else write(1, fail, sizeof(fail) - 1);
#else
  if (!matched) return 1;
#endif
  int (*call)(int) = guarded;
  try {
    call(1);
  } catch (...) {
    return 2;
  }
  return 3;
}
