// [except.ctor]/2: cleanup continues with the live objects in the protected scope.
// XFAIL: ycxx@darwin-arm64 ycxx's own Mach-O link does not take handler LSDAs yet (#72).
// CHECKS: forward-jump-normal forward-jump-outer-throws forward-jump-inner-throws siblings-normal siblings-throw temporaries array-elements members
#include "../coverage-checks.h"

int trace;

struct Guard {
  int digit;
  bool raises;

  ~Guard() noexcept(false) {
    trace = trace * 10 + digit;
    if (raises) throw digit;
  }
};

int forward_jump(int failing) {
  trace = 0;
  try {
    Guard outer{1, failing == 1};
    try {
      Guard inner{2, failing == 2};
      goto done;
    } catch (int code) {
      if (code != 2) return -1;
      trace = trace * 10 + 4;
    }
  } catch (int code) {
    if (code != 1) return -2;
    trace = trace * 10 + 3;
  }
done:
  return trace;
}

int siblings(bool throws) {
  trace = 0;
  try {
    Guard oldest{1, false};
    Guard middle{2, throws};
    Guard newest{3, false};
  } catch (int code) {
    if (code != 2) return -1;
    trace = trace * 10 + 4;
  }
  return trace;
}

int temporaries() {
  trace = 0;
  try {
    (void(Guard{1, false}), void(Guard{2, true}), void(Guard{3, false}));
  } catch (int code) {
    if (code != 2) return -1;
    trace = trace * 10 + 4;
  }
  return trace;
}

int array_elements() {
  trace = 0;
  try {
    Guard elements[3]{{1, false}, {2, true}, {3, false}};
  } catch (int code) {
    if (code != 2) return -1;
    trace = trace * 10 + 4;
  }
  return trace;
}

struct Members {
  Guard first, second, third;

  ~Members() noexcept(false) { trace = trace * 10 + 9; }
};

int members() {
  trace = 0;
  try {
    Members object{{1, false}, {2, true}, {3, false}};
  } catch (int code) {
    if (code != 2) return -1;
    trace = trace * 10 + 4;
  }
  return trace;
}

int main() {
  ycxx_test::Checks<8> checks;
  checks.check("forward-jump-normal", forward_jump(0) == 21);
  checks.check("forward-jump-outer-throws", forward_jump(1) == 213);
  checks.check("forward-jump-inner-throws", forward_jump(2) == 241);
  checks.check("siblings-normal", siblings(false) == 321);
  checks.check("siblings-throw", siblings(true) == 3214);
  checks.check("temporaries", temporaries() == 3214);
  checks.check("array-elements", array_elements() == 3214);
  checks.check("members", members() == 93214);
  checks.report();
  return checks.passed() ? 0 : 1;
}
