// CHECKS: int-instantiation double-instantiation distinct-instantiations same-instantiation
// CHECKS: dependent-int-member dependent-double-member char-layout long-long-layout
#include "../coverage-checks.h"
// Local classes (#117), spec-only: a local class in a function template is instantiated with the
// function; each specialization has its own distinct local class, which can use the template
// parameter for a member type ([temp.inst], [temp.local], [class.local]).
template <class A, class B> struct same { static constexpr bool value = false; };
template <class A> struct same<A, A> { static constexpr bool value = true; };

template <class T> auto make(T v) {
  struct Holder {
    T value;
    T twice() const { return value + value; }
  };
  return Holder{v};
}

template <class T> int size_of_local() {
  struct L { T a; T b; };
  return sizeof(L);
}

using Coverage = ycxx_test::Checks<8>;

int exercise(Coverage& checks) {
  auto i = make(21);
  auto d = make(1.5);
  checks.check("int-instantiation", !(i.twice() != 42));
  checks.check("double-instantiation", !(d.twice() != 3.0));
  checks.check("distinct-instantiations", !(same<decltype(i), decltype(d)>::value));
  checks.check("same-instantiation", !(!same<decltype(i), decltype(make(7))>::value));
  checks.check("dependent-int-member", !(!same<decltype(i.value), int>::value));
  checks.check("dependent-double-member", !(!same<decltype(d.value), double>::value));
  checks.check("char-layout", !(size_of_local<char>() != 2));
  checks.check("long-long-layout", !(size_of_local<long long>() != 2 * sizeof(long long)));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
