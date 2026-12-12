// CHECKS: values peer-check
#include "../coverage-checks.h"
// #3748: a conjunction of negated variable-template-ids ([expr.log.and], [expr.unary.op]) as a
// value-dependent template argument in a signature ([temp.over.link]/5). libycxx's `any(T&&)`
// writes `enable_if_t<!is_same_v<VT, any> && !__is_in_place_type_t<VT>, int>`. The peer, compiled
// by Clang, calls the specializations defined here under the names Clang and GCC give them
// (`aa <expression> <expression>`, left to right for `a && b && c`).
// PEER: conjunction-signature-peer.cpp
template <bool B> struct ic { static constexpr bool value = B; };
template <class T, class U> inline constexpr bool same = __is_same(T, U);
template <class T> inline constexpr bool small = sizeof(T) < 4;
template <class T> ic<!same<T, int> && !small<T>> f(T) { return {}; }
template <class T> ic<same<T, long> && small<T> && !same<T, char>> g(T) { return {}; }

int peer_check();
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  checks.fail_if("values", (!decltype(f(1L))::value || decltype(f('c'))::value || decltype(f(1))::value ||
                            decltype(g(1L))::value) ? true : false);
  f(1L);
  f('c');
  g(1L);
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
