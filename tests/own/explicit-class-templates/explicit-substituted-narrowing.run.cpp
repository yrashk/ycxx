// CHECKS: a-tag b-tag c-tag
#include "../coverage-checks.h"
// #715 review: an explicit-specifier that narrows or is not constant once substituted is an
// invalid expression, so deduction fails and another candidate is chosen
// ([temp.deduct.general]/8, [dcl.fct.spec]).
// EXIT: 0
struct NC { static bool value; };
bool NC::value = true;
struct K { static constexpr bool value = true; };

struct S {
  int tag;
  template <class U> explicit(sizeof(U)) S(U) : tag(1) {}
  S(double) : tag(2) {}
};

struct T {
  int tag;
  template <class U> explicit(U::value) T(U, int) : tag(1) {}
  T(NC, long) : tag(2) {}
};

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  S a(1);  // sizeof(int) narrows to bool: S(double)
  checks.fail_if("a-tag", (a.tag != 2) ? true : false);
  T b(NC{}, 0);  // NC::value is not constant: T(NC, long)
  checks.fail_if("b-tag", (b.tag != 2) ? true : false);
  T c(K{}, 0);  // explicit(true), but direct-initialization keeps it
  checks.fail_if("c-tag", (c.tag != 1) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
