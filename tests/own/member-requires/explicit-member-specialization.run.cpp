// CHECKS: one two-20 two-2 two-50
#include "../coverage-checks.h"
// #1417 review [temp.expl.spec]: an explicit specialization of a constrained member of a class
// template specialization names the member whose constraints that specialization satisfies.
template<class T> struct One {
  int f() requires (sizeof(T) == 4) { return 1; }
};
template<class T> struct Two {
  int f() requires (sizeof(T) == 4) { return 1; }
  int f() requires (sizeof(T) != 4) { return 2; }
  int g() { return 5; }
};
template<> int One<int>::f() { return 10; }
template<> int Two<int>::f() { return 20; }
template<> int Two<int>::g() { return 50; }
using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  checks.check("one", bool(One<int>{}.f() == 10));
  checks.check("two-20", bool(Two<int>{}.f() == 20));
  checks.check("two-2", bool(Two<char>{}.f() == 2));
  checks.check("two-50", bool(Two<int>{}.g() == 50));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
