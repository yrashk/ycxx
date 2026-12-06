// CHECKS: scaled numerator
#include "../../coverage-checks.h"
// [temp.res.general], [temp.alias], [temp.arg.nontype]/4: inside a function template's body, an
// alias whose structural argument is a dependent immediate call takes the function's parameters,
// as libycxx's `duration_cast` uses `ratio_divide<_Period, typename _ToDuration::period>`. The
// body is analysed again with its arguments bound.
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
template <Value V> struct Result { using type = Pair<V.num, V.den>; };
template <class A, class B> consteval Value divide_of() { return {A::num * B::den, A::den * B::num, true}; }
}  // namespace detail

template <class A, class B> using divide = typename detail::Result<detail::divide_of<A, B>()>::type;

template <class P> struct Holder { using period = P; };

template <class To, class P> constexpr long scaled() {
  using factor = divide<P, typename To::period>;
  return factor::num * 100 + factor::den;
}
template <class P> constexpr long numerator() { return divide<P, Pair<1, 4>>::num; }

static_assert(scaled<Holder<Pair<1, 2>>, Pair<1, 4>>() == 204);
static_assert(scaled<Holder<Pair<1, 3>>, Pair<1, 1>>() == 301);
static_assert(numerator<Pair<1, 2>>() == 4);

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) { checks.check("scaled", bool(scaled<Holder<Pair<1, 2>>, Pair<1, 4>>() == 204));
  checks.check("numerator", bool(numerator<Pair<3, 1>>() == 12));
  return 0; }

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
