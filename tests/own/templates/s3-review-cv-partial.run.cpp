// CHECKS: is-const use-2 use-1
#include "../coverage-checks.h"
// ζ s3 (#88), from the step's review: partial specializations for `const T` are not the primary
// template's own arguments, and the most specialized matching one is used
// ([temp.spec.partial.general], [temp.spec.partial.order]).
// EXIT: 0
template<class T> struct is_const { int g() { return 0; } };
template<class T> struct is_const<const T> { int g() { return 1; } };
template<class T> constexpr int r = 0;
template<class T> constexpr int r<T*> = 1;
template<class T> constexpr int r<const T> = 2;
template<class T> int use() { return r<T>; }
using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  checks.fail_if("is-const", bool(is_const<const int>{}.g() != 1 || is_const<int>{}.g() != 0));
  checks.check("use-2", bool(use<int* const>() == 2));
  checks.check("use-1", bool(use<int*>() == 1));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
