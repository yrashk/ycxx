// Throwing from the mandatory catch parameter copy calls std::terminate ([except.throw],
// [except.terminate]). The base handler has a different type from the exception object.
// EXIT: 42
// REQUIRES: linux
// PARITY: #1930

// Both Linux targets use SIGABRT 6 and int for sig_atomic_t.
extern "C" void _Exit(int);
extern "C" void (*signal(int, void (*)(int)))(int);
constexpr int sigabrt = 6;
volatile int copying;

struct Base {
  Base() noexcept {}
  Base(const Base&) {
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

extern "C" void aborted(int) { _Exit(copying == 1 ? 42 : 4); }

int main() {
  signal(sigabrt, aborted);
  try {
    return handle();
  } catch (...) {
    return 3;
  }
}
