// CHECKS: pair-1 pair-2 pair-1-2
#include "../coverage-checks.h"
// #1417 [dcl.decl.general], [temp.mem], [over.match.best.general], [temp.func.order]: a member
// function template of a class template with a trailing requires-clause that names both the
// enclosing class template's parameter and the member template's own parameter.
template<class A, class B> concept SameSize = sizeof(A) == sizeof(B);

template<class T>
struct Pair {
  template<class U> static int match(U) requires SameSize<T, U> { return 1; }
  template<class U> static int match(U) requires (!SameSize<T, U>) { return 2; }
};

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  checks.fail_if("pair-1", (Pair<int>::match(1u) != 1) ? true : false);
  checks.fail_if("pair-2", (Pair<int>::match('c') != 2) ? true : false);
  checks.fail_if("pair-1-2", (Pair<char>::match('c') != 1) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
