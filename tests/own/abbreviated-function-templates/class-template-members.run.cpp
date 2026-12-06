// CHECKS: w w-f w-g s-f
#include "../coverage-checks.h"
// A class template's abbreviated member, defined outside the class after only the class's
// template-head: its invented parameters make the member template's own head, a second one
// ([dcl.fct]/22, [temp.mem]/1, #286). With an explicit second head, they extend it.
template <class T> concept Small = sizeof(T) <= 4;

template <class C> struct W {
  int n = 0;
  W() = default;
  W(auto x);
  int f(auto x);
  int f(Small auto x, C);
  int f(auto x, C);
  int count(auto... xs);
  template <class U> int g(U, auto x);
  static C s(auto x);
};
template <class C> W<C>::W(auto x) : n(int(sizeof(x) + sizeof(C))) {}
template <class C> int W<C>::f(auto x) { return int(sizeof(x) + sizeof(C)); }
template <class C> int W<C>::f(Small auto, C) { return 1; }
template <class C> int W<C>::f(auto, C) { return 2; }
template <class C> int W<C>::count(auto... xs) { return int(sizeof...(xs) + sizeof(C)); }
template <class C> template <class U> int W<C>::g(U, auto x) { return int(sizeof(U) + sizeof(x)); }
template <class C> C W<C>::s(auto x) { return C(x) + 1; }

// Member templates that differ only in their head's or their invented parameters'
// type-constraints are overloads ([temp.over.link]/6, [temp.func.order]).
struct S {
  template <class T> int f(T) { return 2; }
  template <Small T> int f(T) { return 1; }
  template <class T> int g(T);
  template <Small T> int g(T);
  int h(Small auto);
  int h(auto);
};
template <class T> int S::g(T) { return 2; }
template <Small T> int S::g(T) { return 1; }
int S::h(Small auto) { return 1; }
int S::h(auto) { return 2; }

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  W<char> w;
  checks.fail_if("w", (W<char>(1.0).n != 9 || w.f(1) != 5 || w.count(1, 2) != 3) ? true : false);
  checks.fail_if("w-f", (w.f(1, 'c') != 1 || w.f(1.0, 'c') != 2) ? true : false);
  checks.fail_if("w-g", (w.g(1, 2.0) != 12 || W<int>::s(2L) != 3) ? true : false);
  S s;
  checks.fail_if("s-f", (s.f(1) != 1 || s.f(1.0) != 2 || s.g(1) != 1 || s.g(1.0) != 2 || s.h(1) != 1 || s.h(1.0) != 2) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
// EXIT: 0
