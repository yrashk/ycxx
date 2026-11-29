// [except.spec], [temp.friend]: a bare `noexcept` on a friend a class template defines, or on a
// friend function template, makes each specialization non-throwing, as `noexcept(true)` does.
template <class T> concept any = true;
template <class T>
struct S {
  friend int a(S) noexcept { return 1; }
  friend int b(S) noexcept(true) { return 1; }
  friend int c(S) { return 1; }
  friend int d(S) noexcept requires any<T> { return 1; }
  template <class U> friend int e(S, U) noexcept { return 1; }
};
struct P {
  template <class U> friend int f(P, U) noexcept { return 1; }
  template <class U> friend int g(P, U) { return 1; }
};
static_assert(noexcept(a(S<int>{})));
static_assert(noexcept(b(S<int>{})));
static_assert(!noexcept(c(S<int>{})));
static_assert(noexcept(d(S<int>{})));
static_assert(noexcept(e(S<int>{}, 0)));
static_assert(noexcept(f(P{}, 0)));
static_assert(!noexcept(g(P{}, 0)));
int main() { return a(S<long>{}) + d(S<long>{}) - 2; }
