// CHECKS: ns-outer p-1 p-2
#include "../coverage-checks.h"
// #256: the static data members of a class template in a namespace and of a partial
// specialization, defined outside their classes ([temp.static], [temp.spec.partial.member]).
// A member class's (`Outer<T>::Inner::k`) waits on #1187.
// EXIT: 0
namespace ns {
template <class T> struct Outer { static int k; };
template <class T> int Outer<T>::k = int(sizeof(T)) * 3;
}
template <class T> struct P { static int which; };
template <class T> int P<T>::which = 1;
template <class T> struct P<T*> { static int which; };
template <class T> int P<T*>::which = 2;
using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  checks.check("ns-outer", bool(ns::Outer<short>::k == 6));
  checks.check("p-1", bool(P<int>::which == 1));
  checks.check("p-2", bool(P<int*>::which == 2));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
