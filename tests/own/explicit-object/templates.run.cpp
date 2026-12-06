// CHECKS: deduced-cvref by-value-this inherited-member class-template-operators
#include "../coverage-checks.h"
// #312: deducing `this` ([dcl.fct]/6, [temp.deduct.call]): an explicit object parameter of a
// member function template deduces from the object expression as any parameter does from its
// argument, by forwarding reference, by value and through a derived class.
// EXIT: 0
template <class T, class U> constexpr bool same = false;
template <class T> constexpr bool same<T, T> = true;

struct S {
  int v = 1;
  template <class Self> int kind(this Self&&) {
    if constexpr (same<Self, S&>) return 1;
    else if constexpr (same<Self, const S&>) return 2;
    else if constexpr (same<Self, S>) return 3;
    else return 4;
  }
  template <class Self> int copy(this Self self) { return same<Self, S> ? self.v : -1; }
};

struct Base {
  template <class Self> int name(this const Self&) { return Self::id; }
};
struct Derived : Base { static constexpr int id = 7; };

template <class T> struct Box {
  T value;
  template <class Self> constexpr auto&& get(this Self&& self) { return static_cast<Self&&>(self).value; }
  constexpr T operator*(this const Box& self) { return self.value; }
};

// The shape of std::constant_wrapper's pseudo-mutators ([const.wrap.class]).
template <int V> struct ci {
  static constexpr int value = V;
  template <class T> constexpr auto operator++(this T) noexcept -> ci<(T::value + 1)> { return {}; }
  template <class T, class R> constexpr auto operator+=(this T, R) noexcept -> ci<(T::value + R::value)> { return {}; }
};
static_assert(same<decltype(++ci<1>{}), ci<2>>);
static_assert(same<decltype(ci<1>{} += ci<4>{}), ci<5>>);

constexpr int constant() { return Box<int>{4}.get() + *Box<int>{5}; }
static_assert(constant() == 9);

using Coverage = ycxx_test::Checks<4>;

int exercise(Coverage& checks) {
  S s;
  const S cs;
  checks.check("deduced-cvref", !(s.kind() != 1 || cs.kind() != 2 || S{}.kind() != 3 || static_cast<const S&&>(s).kind() != 4));
  checks.check("by-value-this", !(s.copy() != 1 || cs.copy() != 1));
  checks.check("inherited-member", !(Derived{}.name() != 7));
  Box<int> b{3};
  b.get() = 8;
  checks.check("class-template-operators", !(b.get() != 8 || *b != 8 || Box<long>{9}.get() != 9));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
