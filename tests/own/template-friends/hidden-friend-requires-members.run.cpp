// CHECKS: before-data-member before-member-function last-friend
#include "../coverage-checks.h"
// AGENTS.md (item splitter): a friend's trailing requires-clause in a class template, followed by
// each kind of member that can come next ([class.mem.general], [dcl.decl.general]/4).
template <class T> concept any = true;
template <class T>
struct S {
  T v;
  friend constexpr int a(S) requires any<T> { return 1; }
  int data = 2;
  friend constexpr int b(S) requires requires(T t) { t + t; } { return 3; }
  constexpr int fn() const { return 4; }
  friend constexpr int c(S) requires (sizeof(T) > 0) { return 5; }
  struct Inner { int x = 6; };
  friend constexpr int d(S) requires any<T> && (sizeof(T) > 0) { return 7; }
  using type = int;
  friend constexpr int e(S) requires any<T> { return 8; }
  static_assert(sizeof(T) > 0);
  template <class U> friend constexpr int f(S, U) requires any<U> { return 9; }
public:
  friend constexpr int g(S) noexcept requires any<T> { return 10; }
  template <class U> static constexpr int h(U) requires any<U> { return 11; }
  friend constexpr int i(S) requires any<T> { return 12; }
};
static_assert(a(S<int>{}) == 1 && S<int>{}.data == 2 && b(S<int>{}) == 3 && S<int>{}.fn() == 4);
static_assert(c(S<int>{}) == 5 && S<int>::Inner{}.x == 6 && d(S<int>{}) == 7 && e(S<int>{}) == 8);
static_assert(f(S<int>{}, 0) == 9 && g(S<int>{}) == 10 && S<int>::h(0) == 11 && i(S<int>{}) == 12);
static_assert(noexcept(g(S<int>{})));
int main() {
  S<long> s{};
  ycxx_test::Checks<3> checks;
  checks.check("before-data-member", a(s) == 1);
  checks.check("before-member-function", b(s) == 3);
  checks.check("last-friend", i(s) == 12);
  checks.report();
  return checks.passed() ? 0 : 1;
}
