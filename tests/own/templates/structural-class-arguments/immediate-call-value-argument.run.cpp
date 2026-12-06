// CHECKS: sum-num twice
#include "../../coverage-checks.h"
// [temp.arg.nontype]/4, [temp.dep.constexpr], [expr.const], [ratio.arithmetic]: an alias template's
// structural argument is a dependent immediate call whose explicit arguments mix types and a
// concrete integral value, like libycxx's `__ratio_add_of<_R1, _R2, false>()`, and whose producer
// has one or three template parameters.
// EXIT: 0
template <long N, long D> struct Pair {
  static constexpr long num = N;
  static constexpr long den = D;
};

namespace detail {

struct Value {
  long num;
  long den;
  bool ok;
};

template <Value V> struct Result {
  using type = Pair<V.ok ? V.num : 0, V.ok ? V.den : 1>;
};

template <class A, class B, bool Negate> consteval Value add_of() {
  return {A::num * B::den + (Negate ? -B::num : B::num) * A::den, A::den * B::den, true};
}

template <class A> consteval Value twice_of() { return {2 * A::num, A::den, true}; }

}  // namespace detail

template <class A, class B> using add = typename detail::Result<detail::add_of<A, B, false>()>::type;
template <class A, class B> using subtract = typename detail::Result<detail::add_of<A, B, true>()>::type;
template <class A> using twice = typename detail::Result<detail::twice_of<A>()>::type;

using Sum = add<Pair<1, 2>, Pair<1, 3>>;
using Difference = subtract<Pair<1, 2>, Pair<1, 3>>;
static_assert(Sum::num == 5 && Sum::den == 6);
static_assert(Difference::num == 1 && Difference::den == 6);
static_assert(__is_same(Sum, Pair<5, 6>) && __is_same(Difference, Pair<1, 6>));
static_assert(__is_same(twice<Pair<3, 4>>, Pair<6, 4>));

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) { checks.check("sum-num", bool(Sum::num - Difference::num == 4));
  checks.check("twice", bool(twice<Pair<1, 2>>::num == 2));
  return 0; }

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
