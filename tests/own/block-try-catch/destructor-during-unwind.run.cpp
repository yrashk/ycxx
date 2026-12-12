// [except.terminate]: a second exception escaping a destructor during cleanup terminates.
// XFAIL: ycxx@darwin-arm64 ycxx's own Mach-O link does not take handler LSDAs yet (#72).
// CHECKS: double-unwind-terminates
// EXIT-CHECK: double-unwind-terminates
extern "C" void _Exit(int);
extern "C" void (*signal(int, void (*)(int)))(int);
constexpr int sigabrt = 6;

volatile int trace;

struct Guard {
  int digit;

  ~Guard() noexcept(false) {
    trace = trace * 10 + digit;
    if (digit == 2) throw 2;
  }
};

void collide() {
  Guard older{1};
  Guard newer{2};
  throw 1;
}

extern "C" void aborted(int) { _Exit(trace == 2 ? 0 : 1); }

int main() {
  signal(sigabrt, aborted);
  try {
    collide();
  } catch (...) {
    return 2;
  }
  return 3;
}
