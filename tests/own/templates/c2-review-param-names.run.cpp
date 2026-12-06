// CHECKS: b-f b-g
#include "../coverage-checks.h"
// ζ c2 (#88), from the step's review: a member defined outside its class template uses its own
// parameters' names, not the in-class declaration's ([dcl.fct]/9, [temp.mem.func]).
// EXIT: 0
int x = 100;
template<class T> struct B {
  int f(int y, int x) const;
  int g(int) const;
};
template<class T> int B<T>::f(int x, int y) const { return x - y; }
template<class T> int B<T>::g(int x) const { return x; }
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  B<int> b;
  checks.fail_if("b-f", (b.f(5, 3) != 2) ? true : false);
  checks.fail_if("b-g", (b.g(3) != 3) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
