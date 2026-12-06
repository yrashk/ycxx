// CHECKS: f-result peer-check
#include "../coverage-checks.h"
// #1855: a call through a dependent nested-name-specifier (`G::min()`) as a value-dependent
// template argument, alone or as an operator's operand ([temp.dep.constexpr], [temp.names]/3).
// libycxx's uniform_random_bit_generator (`ycxx/core/urbg.hpp`) requires
// `bool_constant<(G::min() < G::max())>::value`. Substitution calls the function again and
// evaluates the call ([temp.deduct.general]/7); a call that is invalid removes the candidate (/8).
// The peer, compiled by Clang, defines the same specializations under the names Clang gives them.
// PEER: qualified-calls-peer.cpp
template <bool B> struct bc { static constexpr bool value = B; };
template <int N> struct ic { static constexpr int value = N; };
struct R {
  static constexpr unsigned min() { return 0; }
  static constexpr unsigned max() { return 9; }
  static constexpr int sq(int x) { return x * x; }
};
struct W {
  static constexpr unsigned min() { return 9; }
  static constexpr unsigned max() { return 0; }
};
struct N {};

template <class G> concept urbg = requires {
  { G::min() };
  requires bc<(G::min() < G::max())>::value;
};
static_assert(urbg<R> && !urbg<W> && !urbg<N>);
template <class G> concept ordered = bc<(G::min() < G::max())>::value;
static_assert(ordered<R> && !ordered<W>);
template <class G> constexpr bool var = bc<(G::min() < G::max())>::value;
static_assert(var<R> && !var<W>);
template <class G> constexpr bool zero = bc<G::min() == 0>::value;
static_assert(zero<R> && !zero<W>);
template <class G> struct S { static constexpr bool v = bc<(G::min() < G::max())>::value; };
static_assert(S<R>::v && !S<W>::v);
template <class G> requires bc<(G::min() < G::max())>::value constexpr int constrained() { return 5; }
static_assert(constrained<R>() == 5);

template <class G> int f(bc<(G::min() < G::max())>*) { return 1; }
template <class G> int g(ic<G::sq(3)>*) { return 2; }
template <class G> int h(ic<G::sq(3)>*) { return 3; }
template <class G> int h(...) { return 4; }
int peer_check();
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  bc<true>* p = nullptr;
  ic<9>* q = nullptr;
  checks.fail_if("f-result", (f<R>(p) + g<R>(q) + h<R>(q) + h<N>(q) != 10) ? true : false);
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
