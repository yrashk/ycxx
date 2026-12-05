// [except.spec]/5: in a noexcept function, a try block's class handler takes the exceptions it
// matches, and one it does not match calls std::terminate though a caller has a catch (...)
// handler ([except.terminate]); the abort is observed (#2454).
// EXIT: 42
// REQUIRES: linux
// PARITY: #1930

// The C library's, declared here so the test reaches no system header (SIGABRT is 6 on both
// Linux targets).
extern "C" void _Exit(int);
extern "C" void (*signal(int, void (*)(int)))(int);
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
  if (guarded(0) != 1) return 1;
  int (*call)(int) = guarded;
  try {
    call(1);
  } catch (...) {
    return 2;
  }
  return 3;
}
