// CHECKS: w-g l-result p b-sum b-f
#include "../coverage-checks.h"
// #1893 [dcl.type.decltype], [temp.deduct.general]/7, [temp.mem]
// A member function template's trailing return type names a dependent call or operator. Each
// specialization reads it again in its class, with the class's template arguments when the class
// is a specialization.
template <class, class> constexpr bool same = false;
template <class T> constexpr bool same<T, T> = true;

long h(const char* s) { return s[0] == 'a' ? 2 : 3; }
int h(int i) { return i + 1; }
struct X { int x; };

struct W {
  template <class A> auto g(A a) -> decltype(h(a)) { return h(a); }
  template <class A> static auto s(A a) -> decltype(h(a)) { return h(a); }
  template <class A> auto later(A a) -> decltype(h(a));
};
template <class A> auto W::later(A a) -> decltype(h(a)) { return h(a); }
static_assert(same<decltype(W{}.g("ab")), long>);
static_assert(same<decltype(W::s(1)), int>);

// std::less<void>'s shape: an operator on forwarded parameters.
struct Less {
  template <class T, class U>
  constexpr auto operator()(T&& t, U&& u) const -> decltype(static_cast<T&&>(t) < static_cast<U&&>(u)) {
    return t < u;
  }
};
static_assert(same<decltype(Less{}(1, 2L)), bool>);
static_assert(Less{}(1, 2) && !Less{}(2, 1));

// Called through a forwarding wrapper, as an algorithm calls its comparator.
template <class F> struct Ref {
  F& f;
  template <class... A> constexpr bool operator()(A&&... a) const { return static_cast<bool>(f(static_cast<A&&>(a)...)); }
};

// A substitution failure removes the member template from the overload set.
struct P {
  template <class T> auto f(T t) -> decltype(t.x) { return 1; }
  int f(long) { return 2; }
};

template <class K> struct Box {
  K k;
  template <class A> auto sum(A a) -> decltype(h(a) + K()) { return h(a) + k; }
  template <class A> auto braced(A a) -> decltype(h(a) + K{}) { return h(a) + k; }
  template <class A> auto converted(A a) -> decltype(h(K(a))) { return h(K(a)) + k; }
  template <class A> auto later(A a) -> decltype(h(a) + K());
  template <class T> auto f(T t) -> decltype(t.x + K()) { return 1; }
  int f(long) { return 2; }
  auto plain(K a) -> decltype(h(a)) { return h(a); }
};
template <class K> template <class A> auto Box<K>::later(A a) -> decltype(h(a) + K()) { return h(a) - k; }
static_assert(same<decltype(Box<double>{}.sum(1)), double>);
static_assert(same<decltype(Box<char>{}.sum("a")), long>);

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  W w;
  checks.fail_if("w-g", (w.g("ab") != 2 || w.g(1) != 2 || W::s("x") != 3 || w.later(4) != 5) ? true : false);
  Less l;
  Ref<Less> r{l};
  checks.fail_if("l-result", (!l(1, 2) || l(2.5, 1) || !r(1, 2) || r(3, 2)) ? true : false);
  checks.fail_if("p", (P{}.f(X{4}) != 1 || P{}.f(3) != 2) ? true : false);
  Box<int> b{5};
  checks.fail_if("b-sum", (b.sum(1) != 7 || b.braced(2) != 8 || b.converted(3) != 9 || b.later(6) != 2) ? true : false);
  checks.fail_if("b-f", (b.f(X{1}) != 1 || b.f(3) != 2 || b.plain(3) != 4) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
