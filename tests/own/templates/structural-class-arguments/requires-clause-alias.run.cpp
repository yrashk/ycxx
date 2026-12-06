// CHECKS: converted-source explicit-only-source whole-6 whole-negative-1
#include "../../coverage-checks.h"
// [temp.alias]/2, [temp.constr.decl], [temp.constr.atomic], [temp.over.link]: a trailing
// requires-clause names an alias over a record-valued consteval call with dependent arguments,
// as libycxx's `duration` converting constructor does with
// `ratio_divide<typename _Period2::type, period>::den == 1`. Each use substitutes the alias
// again and evaluates the call. A redeclaration with the same constraint is the same template.
// EXIT: 0
template <long N, long D> struct Pair {
  static constexpr long num = N;
  static constexpr long den = D;
  using type = Pair;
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

template <class P> struct Duration {
  int source = 0;
  Duration() = default;
  template <class Q>
    requires(divide<typename Q::type, P>::den == 1)
  constexpr Duration(Q) : source(1) {}
  template <class Q>
    requires(divide<typename Q::type, P>::den != 1)
  constexpr explicit Duration(Q) : source(2) {}
};

template <class Q>
  requires(divide<Q, Pair<1, 2>>::den == 1)
int whole(Q);
template <class Q>
  requires(divide<Q, Pair<1, 2>>::den == 1)
int whole(Q) {
  return divide<Q, Pair<1, 2>>::num;
}
template <class Q> int whole(Q) { return -1; }

static_assert(__is_constructible(Duration<Pair<1, 2>>, Pair<1, 1>));
static_assert(Duration<Pair<1, 2>>(Pair<1, 1>{}).source == 1);
static_assert(Duration<Pair<1, 2>>(Pair<1, 3>{}).source == 2);

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  Duration<Pair<1, 2>> converted = Pair<3, 1>{};
  Duration<Pair<1, 2>> explicit_only(Pair<1, 3>{});
  checks.check("converted-source", bool(converted.source == 1));
  checks.check("explicit-only-source", bool(explicit_only.source == 2));
  checks.check("whole-6", bool(whole(Pair<3, 1>{}) == 6));
  checks.check("whole-negative-1", bool(whole(Pair<1, 3>{}) == -1));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
