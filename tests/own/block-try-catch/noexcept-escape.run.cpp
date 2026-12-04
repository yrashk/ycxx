// [except.spec]/5: an exception leaving a noexcept function calls std::terminate, though the
// function has a try block whose handler takes the exceptions of its own calls (#2184). The
// abort from std::terminate ([except.terminate]) is observed.
// EXIT: 42
// REQUIRES: linux
// PARITY: #1930

// The C library's, declared here so the test reaches no system header (SIGABRT is 6 on both
// Linux targets).
extern "C" void _Exit(int);
extern "C" void (*signal(int, void (*)(int)))(int);
constexpr int sigabrt = 6;

struct Problem {
  int code;
};
void fail(int code) { throw Problem{code}; }

extern "C" void aborted(int) { _Exit(42); }

int escape(int code) noexcept {
  int seen = 0;
  try {
    fail(code);
  } catch (...) {
    seen = 1;
  }
  if (seen == 1) fail(code + 1);  // no handler: terminates here
  return seen;
}

int main() {
  signal(sigabrt, aborted);
  try {
    return escape(1);
  } catch (...) {
    return 2;
  }
}
