// CHECKS: at peer
#include "../coverage-checks.h"
// #297: function templates whose return types hold a non-type pack's element `Vs...[I]`, mangled
// `X sy <template-param> <expression> E` (Itanium C++ ABI §5.1.6). The Clang peer declares only
// `at` and `tail`, whose indices (a parameter, `sizeof...` arithmetic) Clang and GCC write alike,
// so its calls link against the specializations this object defines. A literal index differs
// (DECISIONS §1.7), checked by tests/daemon/compatibility.py.
// PEER: pack-index-values-peer.cpp
// EXIT: 0
template <int... Vs> struct X { static constexpr int v = (Vs + ... + 0); };
template <int I, int... Vs> X<Vs...[I]> at(X<Vs...>) { return {}; }
template <int... Vs> X<Vs...[sizeof...(Vs) - 1]> tail(X<Vs...>) { return {}; }

int peer();

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  checks.fail_if("at", (at<1>(X<4, 5, 6>{}).v != 5 || tail(X<1, 2, 3>{}).v != 3) ? true : false);
  const int final_status = peer();
  checks.check("peer", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
