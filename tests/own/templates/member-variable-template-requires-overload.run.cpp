// CHECKS: fitting-argument non-fitting-argument constrained-nonstatic-overload
// CHECKS: fallback-nonstatic-overload
#include "../coverage-checks.h"
// #340: a class's static data member template in the requires-clauses of its own member function
// templates selects between overloads ([temp.mem], [temp.constr.constr], [over.match.best]).
// EXIT: 0
template <class A> struct Box {
  template <class T> static constexpr bool fits = sizeof(T) <= sizeof(A);
  template <class T> requires fits<T> static int put(T) { return 1; }
  template <class T> requires (!fits<T>) static int put(T) { return 2; }
};
struct Plain {
  template <class T> static constexpr bool small = sizeof(T) == 1;
  template <class T> requires small<T> int get(T) const { return 10; }
  template <class T> int get(T) const { return 20; }
};
int main() {
  Plain p;
  ycxx_test::Checks<4> checks;
  checks.check("fitting-argument", Box<int>::put('a') == 1);
  checks.check("non-fitting-argument", Box<char>::put(1L) == 2);
  checks.check("constrained-nonstatic-overload", p.get('a') == 10);
  checks.check("fallback-nonstatic-overload", p.get(1) == 20);
  checks.report();
  return checks.passed() ? 0 : 1;
}
