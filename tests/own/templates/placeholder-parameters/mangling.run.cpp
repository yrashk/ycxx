// CHECKS: f-result pn-scoped
#include "../../coverage-checks.h"
// #1244: a function template specialization whose parameter is declared `auto` or
// `decltype(auto)` has Clang's `TnDa`/`TnDc` (and `TpTnDa` for a pack) before its argument in its
// name, as GCC 16 and Clang 23 write (Clang alone also for an empty pack): the peer, compiled by
// the oracle, defines them; this calls them.
// XFAIL: gcc GCC writes no TpTnDa before an empty pack (k<>)
// PEER: mangling-peer.cpp
// EXIT: 0
template<auto X> struct cw {};
template<auto N> int f(cw<N>);
template<auto N> int g();
template<decltype(auto) N> int h();
template<auto... N> int k();
template<class T, auto X> int w(T);
namespace pn { template<auto V> int scoped(); }
struct M { template<auto V> static int mem(); };
template<auto... V> struct pp {};
template<int V> struct ci {};
template<template<auto> class TT> int auto_head();
template<template<int> class TT> int int_head();
template<template<auto...> class TT> int pack_head();
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  checks.fail_if("f-result", (f(cw<7>{}) + g<3>() + g<'c'>() + h<4u>() + k<1, 'a'>() + k<>() + w<int, 2>(1) != 7 + 3 + 99 + 4 + 2 + 0 + 3) ? true : false);
  // Scoped names, and template template parameters whose heads declare placeholders.
  const int final_status = pn::scoped<4>() + M::mem<5>() + auto_head<cw>() + auto_head<ci>() + int_head<cw>() + pack_head<pp>() ==
                 4 + 5 + 6 + 6 + 7 + 8
             ? 0
             : 2;
  checks.check("pn-scoped", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
