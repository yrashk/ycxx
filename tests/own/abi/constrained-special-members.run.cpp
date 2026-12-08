// CHECKS: peer-pair made-a peer-picky peer-destroy peer-calls-back
#include "../coverage-checks.h"
// #2077 item 5: classes whose special members are constrained or overloaded within one kind pass by
// value as their eligible copy constructors and destructor say (Itanium C++ ABI §3.1.2.3): in
// registers when those are trivial (`Pair` with its user-provided assignments, `Picky<long long>`,
// `Destroy<long long>`), by the address of a temporary otherwise, across objects of ycxx and the
// peer compiler.
// PEER: constrained-special-members-peer.cpp
// EXIT: 0
template <class T> constexpr bool assignable = __is_assignable(T&, const T&);
template <class T> constexpr bool const_assignable = __is_assignable(const T&, const T&);
template <class T> concept small = sizeof(T) <= 4;
template <class A, class B> struct Pair {
  A a;
  B b;
  Pair(A x, B y) : a(x), b(y) {}
  Pair(const Pair&) = default;
  Pair(Pair&&) = default;
  Pair& operator=(const Pair& p) requires(assignable<A> && assignable<B>) { a = p.a; b = p.b; return *this; }
  const Pair& operator=(const Pair&) const requires(const_assignable<A> && const_assignable<B>) { return *this; }
};
template <class T> struct Picky {
  T v;
  Picky(T x) : v(x) {}
  Picky(const Picky& o) requires small<T> : v(o.v + 100) {}
  Picky(const Picky&) = default;
};
template <class T> struct Destroy {
  T v;
  Destroy(T x) : v(x) {}
  Destroy(const Destroy&) = default;
  ~Destroy() requires small<T> {}
  ~Destroy() = default;
};
static_assert(!__is_trivially_copyable(Pair<int, long>));
int peer_pair(Pair<int, long> p, int k);
Pair<int, long> peer_make_pair(int v);
long peer_picky(Picky<int> p, Picky<long long> q);
long peer_destroy(Destroy<int> d, Destroy<long long> e);
int peer_calls_back();
int main_pair(Pair<int, long> p, int k) { return p.a * 10 + int(p.b) + k; }
long main_picky(Picky<int> p, Picky<long long> q) { return p.v * 1000 + q.v; }
using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  checks.fail_if("peer-pair", (peer_pair(Pair<int, long>(3, 4), 5) != 39) ? true : false);
  Pair<int, long> made = peer_make_pair(6);
  checks.fail_if("made-a", (made.a != 6 || made.b != 7) ? true : false);
  // The user-provided copy constructor of Picky<int> runs for the argument; Picky<long long>'s is trivial.
  Picky<int> p(1);
  Picky<long long> q(2);
  checks.fail_if("peer-picky", (peer_picky(p, q) != 101 * 1000 + 2) ? true : false);
  checks.fail_if("peer-destroy", (peer_destroy(Destroy<int>(4), Destroy<long long>(5)) != 45) ? true : false);
  const int final_status = peer_calls_back();
  checks.check("peer-calls-back", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
