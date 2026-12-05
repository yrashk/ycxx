// Throwing from the mandatory catch parameter copy calls std::terminate ([except.throw],
// [except.terminate]). The base handler has a different type from the exception object.
// The default argument temporary is still alive because termination starts without unwinding
// the handler frame.
// EXIT: 42
// REQUIRES: linux
// PARITY: #1930

// Both Linux targets use SIGABRT 6 and int for sig_atomic_t.
extern "C" void _Exit(int);
extern "C" void (*signal(int, void (*)(int)))(int);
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
  if (copying != 1) _Exit(4);
  _Exit(guard_state == 1 ? 42 : 5);
}

int main() {
  signal(sigabrt, aborted);
  try {
    return handle();
  } catch (...) {
    return 3;
  }
}
