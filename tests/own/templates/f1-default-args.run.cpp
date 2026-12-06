// CHECKS: which-2 which-1 which-3 make-3 make-3-2 make-7 convert-300 convert-a convert-true
// CHECKS: widen-kind-2 widen-kind-3 widen-kind-1 deduced-wins-1 deduced-wins-2
#include "../coverage-checks.h"
// ζ f1 (#88): default template arguments of function templates: used when a parameter is
// neither specified nor deduced, replaced by an explicit argument, not used when deduction
// succeeds, naming an earlier parameter, and followed by a parameter without a default, which
// function templates allow when it is deduced ([temp.param], [temp.deduct.general],
// [temp.arg.explicit]).
// EXIT: 0
int id(int*) { return 1; }
int id(long*) { return 2; }
int id(char*) { return 3; }

template<class T = long>
int which() {
  T x = 0;
  return id(&x);
}

template<class T = long, int N = 3>
T make() { return N; }

template<class T, class U = T>
U convert(T x) { return x; }

template<class R = long, class T>
int widen_kind(T a) {
  R r = a;
  return id(&r);
}

template<class T = char>
int deduced_wins(T x) { return id(&x); }

using Coverage = ycxx_test::Checks<14>;

static int exercise(Coverage& checks) {
  checks.fail_if("which-2", (which() != 2) ? true : false);
  checks.fail_if("which-1", (which<int>() != 1) ? true : false);
  checks.fail_if("which-3", (which<char>() != 3) ? true : false);
  checks.fail_if("make-3", (make() != 3) ? true : false);
  checks.fail_if("make-3-2", (make<int>() != 3) ? true : false);
  checks.fail_if("make-7", (make<int, 7>() != 7) ? true : false);
  checks.fail_if("convert-300", (convert(300) != 300) ? true : false);
  checks.fail_if("convert-a", (convert<int, char>(65) != 'A') ? true : false);
  checks.fail_if("convert-true", (convert<int, bool>(5) != true) ? true : false);
  checks.fail_if("widen-kind-2", (widen_kind(1) != 2) ? true : false);
  checks.fail_if("widen-kind-3", (widen_kind<char>(1) != 3) ? true : false);
  checks.fail_if("widen-kind-1", (widen_kind<int>('a') != 1) ? true : false);
  checks.fail_if("deduced-wins-1", (deduced_wins(1000) != 1) ? true : false);
  checks.fail_if("deduced-wins-2", (deduced_wins(7L) != 2) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
