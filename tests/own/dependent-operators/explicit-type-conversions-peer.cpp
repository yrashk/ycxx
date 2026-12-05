// The other side of explicit-type-conversions.run.cpp, compiled by Clang: it calls the
// specializations the other side defined (_Z1fI1WE2icIXeqcvT__EsrS2_5valueEES2_,
// _Z1gIiE2icIXplcvT_Li4ELi1EEES1_, _Z1hIiE2icIXpltlT_ELi2EEES1_,
// _Z1kI1AE2icIXplcvT__Li1ELi2EELi0EEES2_, _Z1mI1AE2icIXpltlT_Li1ELi2EELi0EEES2_,
// _Z1nI1AE2icIXscitlT_Li3ELi3EEEES2_).
template <int N> struct ic { static constexpr int value = N; };
struct W {
  static constexpr int value = 3;
  constexpr operator int() const { return 3; }
};
struct A {
  int a, b;
  constexpr A(int x = 0, int y = 0) : a(x), b(y) {}
  constexpr operator int() const { return a + b; }
};
template <class T> ic<(T() == T::value)> f(T);
template <class T> ic<T(4) + 1> g(T);
template <class T> ic<T{} + 2> h(T);
template <class T> ic<T(1, 2) + 0> k(T);
template <class T> ic<T{1, 2} + 0> m(T);
template <class T> ic<static_cast<int>(T{3, 3})> n(T);
int peer_check() {
  f(W{});
  g(1);
  h(1);
  k(A{});
  m(A{});
  n(A{});
  return 0;
}
