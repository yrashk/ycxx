// CHECKS: decltype-f decltype-k pick-nonnull peer-check
#include "../coverage-checks.h"
// #2392: an explicit type conversion `T(args…)` or `T{args…}` ([expr.type.conv]) as an operand
// or `static_cast<T>(e)` ([expr.static.cast]) as an operand of a value-dependent template
// argument. `<span>` requires `bool_constant<_Tp() == _Tp::value>` and
// `bool_constant<static_cast<decltype(_Tp::value)>(_Tp()) == _Tp::value>` in a concept
// (`__constexpr_wrapper_like`). Substitution forms the conversion again with the
// substituted type ([temp.deduct.general]/7); one that is invalid removes the candidate (/8).
// The peer, compiled by Clang, calls the specializations defined here under the names Clang
// gives them (`cv <type> <expression>`, `cv <type> _ <expression>* E`, `tl <type> <expression>* E`,
// `sc <type> <expression>`).
// PEER: explicit-type-conversions-peer.cpp
template <bool B> struct bc { static constexpr bool value = B; };
template <int N> struct ic { static constexpr int value = N; };
struct W {
  static constexpr int value = 3;
  constexpr operator int() const { return 3; }
};
struct A {
  int a, b;
  constexpr A(int x = 0, int y = 0) : a(x), b(y) {}
  constexpr operator int() const { return a + b; }
};
struct N {};

template <class T> concept wrapper_like = bc<T() == T::value>::value;
static_assert(wrapper_like<W> && !wrapper_like<A> && !wrapper_like<N>);
template <class T> concept round_trips = bc<static_cast<decltype(T::value)>(T()) == T::value>::value;
static_assert(round_trips<W> && !round_trips<A>);
template <class T> concept braced = bc<T{} == 0>::value;
static_assert(braced<int> && braced<A> && !braced<N>);
template <class T> constexpr bool var = bc<T(1, 2) == 3>::value;
static_assert(var<A>);
template <class T> struct S { static constexpr int v = ic<T{4, 5} + 0>::value; };
static_assert(S<A>::v == 9);

template <class T> ic<(T() == T::value)> f(T) { return {}; }
template <class T> ic<T(4) + 1> g(T) { return {}; }
template <class T> ic<T{} + 2> h(T) { return {}; }
template <class T> ic<T(1, 2) + 0> k(T) { return {}; }
template <class T> ic<T{1, 2} + 0> m(T) { return {}; }
template <class T> ic<static_cast<int>(T{3, 3})> n(T) { return {}; }
template <class T> int pick(ic<T(7)>*, int) { return 1; }
template <class T> int pick(void*, long) { return 2; }

int peer_check();
using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  checks.fail_if("decltype-f", (decltype(f(W{}))::value != 1 || decltype(g(1))::value != 5 || decltype(h(1))::value != 2) ? true : false);
  checks.fail_if("decltype-k", (decltype(k(A{}))::value != 3 || decltype(m(A{}))::value != 3 ||
      decltype(n(A{}))::value != 6) ? true : false);
  checks.fail_if("pick-nonnull", (pick<int>(nullptr, 0) != 1 || pick<N>(nullptr, 0) != 2) ? true : false);
  f(W{});
  g(1);
  h(1);
  k(A{});
  m(A{});
  n(A{});
  const int final_status = peer_check();
  checks.check("peer-check", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
// EXIT: 0
