// CHECKS: s-compare-2 s-compare-1 s-size s-invoke
#include "../coverage-checks.h"
// #354: a member default sees later class members, while an earlier parameter
// hides a member of the same name ([class.mem.general], [basic.scope.param], [dcl.fct.default]).
// EXIT: 0
struct Source {
  int low;
  template<int A, int B> int get() const { return A + B; }
};

struct S {
  int compare(int below = low < high, int above = high > low);
  unsigned size(char value, unsigned n = sizeof(value)) { return n; }
  int invoke(int sum = source.get<1, 2>(), int below = source.low < high) { return sum + below; }

  static int low;
  static int high;
  static int value;
  static Source source;
};

int S::low = 1;
int S::high = 2;
Source S::source{1};
int S::compare(int below, int above) { return below + above; }

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  S s;
  checks.fail_if("s-compare-2", (s.compare() != 2) ? true : false);
  checks.fail_if("s-compare-1", (s.compare(0) != 1) ? true : false);
  checks.fail_if("s-size", (s.size('x') != sizeof(char)) ? true : false);
  checks.fail_if("s-invoke", (s.invoke() != 4) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
