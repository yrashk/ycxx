// CHECKS: s-1 s-2
#include "../coverage-checks.h"
// #1417 review [temp.over.link]/6, [class.mfct]: an out-of-class definition of a constrained
// member of a class template whose head has its own requires-clause matches by the member's
// trailing requires-clause alone.
template<class T> concept Any = true;
template<class T> concept Small = sizeof(T) <= 2;
template<class T> requires Any<T> struct S {
  int f() requires Small<T>;
  int f() requires (!Small<T>);
};
template<class T> requires Any<T> int S<T>::f() requires Small<T> { return 1; }
template<class T> requires Any<T> int S<T>::f() requires (!Small<T>) { return 2; }
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) { checks.check("s-1", bool(S<char>{}.f() == 1));
  checks.check("s-2", bool(S<int>{}.f() == 2));
  return 0; }

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
