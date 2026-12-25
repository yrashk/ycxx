// CHECKS: implicit-object explicit-object unevaluated non-template
#include "../coverage-checks.h"
// #3745: a member function template of a class template specialization with a deduced return
// type, defined outside the class, is instantiated where it is called so that its return type
// is known ([dcl.spec.auto.general]/11-12, [temp.mem]/1, [temp.inst]/8), with an implicit or an
// explicit object parameter ([dcl.fct]/6), even in an unevaluated operand.
template<class A, class B> struct same { static constexpr bool value = false; };
template<class A> struct same<A, A> { static constexpr bool value = true; };

template<class F> decltype(auto) apply(F&& f, int i) { return f(i); }

template<class T> struct V {
  T value;
  template<class U> auto get(U u) const;
  template<int = 0, class S, class F> constexpr decltype(auto) visit(this S&& self, F&& f);
  template<class S> auto& self_ref(this S& self);
};
template<class T> template<class U> auto V<T>::get(U u) const { return value + u; }
template<class T> template<int, class S, class F>
constexpr decltype(auto) V<T>::visit(this S&& self, F&& f) { return apply(f, self.value); }
template<class T> template<class S> auto& V<T>::self_ref(this S& self) { return self.value; }

struct W {
  template<class U> auto twice(U u) const;
};
template<class U> auto W::twice(U u) const { return u + u; }

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  V<int> v{3};
  checks.check("implicit-object", v.get(2L) == 5 && same<decltype(v.get(2L)), long>::value);
  const auto n = v.visit([](auto x) { return sizeof(x); });
  checks.check("explicit-object", n == sizeof(int) && same<decltype(v.visit([](int x) { return x; })), int>::value);
  checks.check("unevaluated", same<decltype(v.self_ref()), int&>::value && sizeof(V<char>{}.get(1.0)) == sizeof(double));
  checks.check("non-template", W{}.twice(4) == 8);
  v.self_ref() = 7;
  return v.value == 7 ? 0 : 1;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
