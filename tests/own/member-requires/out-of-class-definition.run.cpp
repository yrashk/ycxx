// CHECKS: a-f b-f s
#include "../coverage-checks.h"
// #1417 [temp.mem.func], [temp.over.link], [basic.scope.scope], [dcl.decl.general]: members
// declared in a class template with trailing requires-clauses and defined outside it; each
// definition repeats the requires-clause and matches the declaration with the equivalent
// clause, so overloads differing only in constraints get distinct definitions.
template<class T> concept Small = sizeof(T) <= 2;

template<class T>
struct S {
  int f() requires Small<T>;
  int f() requires (!Small<T>);
  static int g() requires Small<T>;
  S(int) requires Small<T>;
  S(int) requires (!Small<T>);
  int v;
};

template<class T> int S<T>::f() requires Small<T> { return 1; }
template<class T> int S<T>::f() requires (!Small<T>) { return 2; }
template<class T> int S<T>::g() requires Small<T> { return 3; }
template<class T> S<T>::S(int x) requires Small<T> : v(x) {}
template<class T> S<T>::S(int x) requires (!Small<T>) : v(x * 2) {}

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  S<char> a(5);
  S<int> b(6);
  checks.fail_if("a-f", (a.f() != 1 || a.v != 5) ? true : false);
  checks.fail_if("b-f", (b.f() != 2 || b.v != 12) ? true : false);
  checks.fail_if("s", (S<short>::g() != 3) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
