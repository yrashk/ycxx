// CHECKS: s-1 s-2
#include "../coverage-checks.h"
// #1417 review [temp.dep.type], [class.member.lookup]: the injected-class-name naming a member of a
// dependent base in a member's requires-clause is looked up when the constraint is checked.
// XFAIL: ycxx the injected-class-name is reported as incomplete in a requires-clause (#1524)
template<class T> struct Base { static constexpr bool value = sizeof(T) == 4; };
template<class T> struct S : Base<T> {
  int h() requires S::value { return 1; }
  int h() requires (!S::value) { return 2; }
};
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) { checks.check("s-1", bool(S<int>{}.h() == 1));
  checks.check("s-2", bool(S<char>{}.h() == 2));
  return 0; }

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
