// CHECKS: decltype-c peer-check
#include "../coverage-checks.h"
// #209: a comma expression ([expr.comma]) and a C-style cast ([expr.cast]) as operands of a
// value-dependent template argument, in a pack expansion and in a signature. `<mdspan>`'s
// `dextents` writes `extents<I, ((void)Ip, dynamic_extent)...>`. Substitution forms the
// expression again ([temp.deduct.general]/7). The peer, compiled by Clang, calls the
// specializations defined here under the names Clang gives them (`cm <expression> <expression>`,
// `cv <type> <expression>`).
// PEER: comma-and-casts-peer.cpp
template <int... E> struct seq {};
template <int N> struct ic { static constexpr int value = N; };
template <class I, int... E> struct X {
  static constexpr int n = sizeof...(E);
  static constexpr int sum = (0 + ... + E);
};
inline constexpr int dynamic = -1;
template <class I, class S> struct D;
template <class I, int... Ip> struct D<I, seq<Ip...>> {
  using type = X<I, ((void)Ip, dynamic)...>;
  using kept = X<I, ((void)0, Ip * 2)...>;
};
static_assert(D<int, seq<0, 1, 2>>::type::n == 3 && D<int, seq<0, 1, 2>>::type::sum == -3);
static_assert(D<int, seq<>>::type::n == 0 && D<long, seq<5>>::kept::sum == 10);
static_assert(D<int, seq<1, 2, 3>>::kept::sum == 12);

struct W { static constexpr int value = 4; };
template <class T> ic<((void)T::value, 2)> c(T) { return {}; }
template <class T> ic<(T::value, T::value + 1)> d(T) { return {}; }
template <class T> ic<(int)T::value * 3> e(T) { return {}; }

int peer_check();
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  checks.fail_if("decltype-c", (decltype(c(W{}))::value != 2 || decltype(d(W{}))::value != 5 || decltype(e(W{}))::value != 12) ? true : false);
  c(W{});
  d(W{});
  e(W{});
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
