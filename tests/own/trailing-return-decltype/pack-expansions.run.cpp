// CHECKS: call member forward later sfinae resolved invoke declared peer
#include "../coverage-checks.h"
// #1115 [temp.variadic]/5, [dcl.type.decltype], [temp.deduct.general]/7, Itanium C++ ABI §5.1.6
// A trailing `decltype` whose call has a pack expansion `a...` among its arguments is read again
// for each specialization, with the pack bound, and an invalid call removes the candidate. The
// symbol writes the expansion as `sp <expression>`: `DT cl 1h sp fp_ E E`. The peer, compiled by
// the oracle, calls the specializations whose symbols GCC 16 and Clang 23 write alike.
// PEER: pack-expansions-peer.cpp
// EXIT: 0
namespace std {
template <class T> struct remove_reference { using type = T; };
template <class T> struct remove_reference<T&> { using type = T; };
template <class T> T&& forward(typename remove_reference<T>::type& t) noexcept { return static_cast<T&&>(t); }
}  // namespace std

int h() { return 3; }
int h(int) { return 2; }
int h(int, long) { return 1; }
struct S {
  int m(int) { return 6; }
  int m(int, int) { return 7; }
  static int one(int v) { return v; }
};

template <class... A> auto call(A... a) -> decltype(h(a...)) { return h(a...); }
template <class... A> auto member(S s, A... a) -> decltype(s.m(a...)) { return s.m(a...); }
template <class... A> auto forward(A&&... a) -> decltype(h(std::forward<A>(a)...)) { return h(std::forward<A>(a)...); }
template <class T, class... A> auto later(T t, A... a) -> decltype(t.m(a..., 1)) { return t.m(a..., 1); }
template <class... A> auto resolved(A... a) -> decltype(S::one(a...)) { return S::one(a...); }

// A call the pack makes invalid removes the candidate ([temp.deduct.general]/7).
template <class... A> auto pick(int, A... a) -> decltype(h(a...)) { return h(a...); }
template <class... A> int pick(long, A...) { return 9; }

// libycxx's `invoke` shape: a dependent class qualifies the callee.
template <class F, class... A> struct invoker {
  template <class... B> static int run(F f, B... b) { return f(b...); }
};
template <class F, class... A>
auto invoke(F f, A... a) -> decltype(invoker<F, A...>::run(f, a...)) { return invoker<F, A...>::run(f, a...); }
int add(int a, int b) { return a + b; }

// `decltype(a)` of a pack element is the pack's declared pattern ([dcl.type.decltype]/1.3), and
// a function parameter is the callee. (Their casts' symbols are not the oracles' yet, #3723.)
template <class F, class... A>
auto forward_to(F&& f, A&&... a) -> decltype(f(static_cast<decltype(a)&&>(a)...)) { return f(static_cast<decltype(a)&&>(a)...); }
template <class... T> struct list {};
template <class... T> auto declared(T&&... a) -> list<decltype(a)...> { return {}; }
template <class A, class B> constexpr bool same = false;
template <class A> constexpr bool same<A, A> = true;

int peer();

using Coverage = ycxx_test::Checks<9>;

static int exercise(Coverage& checks) {
  checks.fail_if("call", (call() != 3 || call(1) != 2 || call(1, 2L) != 1) ? true : false);
  S s;
  checks.fail_if("member", (member(s, 1) != 6 || member(s, 1, 2) != 7) ? true : false);
  int i = 1;
  checks.fail_if("forward", (forward(i) != 2 || forward(1, 2L) != 1 || forward() != 3) ? true : false);
  checks.fail_if("later", (later(s) != 6 || later(s, 2) != 7) ? true : false);
  checks.fail_if("sfinae", (pick(0, 1) != 2 || pick(0, 1, 2, 3) != 9) ? true : false);
  checks.fail_if("resolved", (resolved(5) != 5) ? true : false);
  checks.fail_if("invoke", (invoke(add, 2, 3) != 5) ? true : false);
  checks.fail_if("declared", (forward_to(add, i, 4) != 5 || !same<decltype(declared(i, 1)), list<int&, int&&>>) ? true : false);
  const int final_status = peer() == 37 ? 0 : 3;
  checks.check("peer", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
