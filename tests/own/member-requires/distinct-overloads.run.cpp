// CHECKS: pick-101 pick-102 pick-104 pick-100
#include "../coverage-checks.h"
// #1417 [basic.scope.scope], [over.load], [class.mem.general]: member function declarations
// that differ only in their trailing requires-clauses do not correspond, so they declare
// distinct overloads in the same class; each is defined and each is reachable.
template<class T> concept One = sizeof(T) == 1;
template<class T> concept Two = sizeof(T) == 2;
template<class T> concept Four = sizeof(T) == 4;

template<class T>
struct Pick {
  int f(int x) requires One<T> { return x + 1; }
  int f(int x) requires Two<T> { return x + 2; }
  int f(int x) requires Four<T> { return x + 4; }
  int f(int x) requires (!One<T> && !Two<T> && !Four<T>) { return x; }
};

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  checks.fail_if("pick-101", (Pick<char>{}.f(100) != 101) ? true : false);
  checks.fail_if("pick-102", (Pick<short>{}.f(100) != 102) ? true : false);
  checks.fail_if("pick-104", (Pick<int>{}.f(100) != 104) ? true : false);
  checks.fail_if("pick-100", (Pick<double>{}.f(100) != 100) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
