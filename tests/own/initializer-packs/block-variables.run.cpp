// EXIT: 0
// #1596: [dcl.init.general], [temp.variadic]:
// Runtime verification of pack expansions in declaration parenthesized initializers.

struct V {
  int a, b;
  constexpr V() : a(10), b(20) {}
  constexpr V(int x, int y) : a(x), b(y) {}
};

struct Agg {
  int a, b;
};

struct AggDmi {
  int a = 7, b = 11;
};

template <class T = int, class U = int>
struct Box {
  T first{};
  U second{};
  constexpr Box() = default;
  constexpr Box(T x, U y) : first(x), second(y) {}
};

template <class... A>
int f(A... args) {
  V v(args...);
  return v.a + v.b;
}

template <class... A>
int g(A... args) {
  Agg a(args...);
  return a.a + a.b;
}

template <class... A>
int g_dmi(A... args) {
  AggDmi a(args...);
  return a.a + a.b;
}

template <class... A>
int h(A... args) {
  int x(args...);
  return x;
}

template <class... A>
int box_fn(A... args) {
  Box b(args...);
  return b.first + b.second;
}

template <class... A>
int auto_fn(A... args) {
  auto x(args...);
  return x;
}

template <class... A>
int static_fn(A... args) {
  static V v(args...);
  return v.a + v.b;
}

template <class... A>
int ref_cap_fn(A&... args) {
  auto lam = [&r(args...)]() { return r; };
  return lam();
}

template <int... Ns>
constexpr V gv((Ns + 0)...);

int main() {
  if (f(1, 2) != 3) return 1;
  if (f() != 30) return 2;
  if (g(4, 5) != 9) return 3;
  if (g() != 0) return 4;
  if (h(7) != 7) return 5;
  if (h() != 0) return 6;
  if (g_dmi() != 18) return 7;
  if (g_dmi(2, 3) != 5) return 8;
  if (box_fn() != 0) return 9;
  if (box_fn(3, 8) != 11) return 10;
  if (auto_fn(12) != 12) return 11;
  if (static_fn(5, 6) != 11) return 12;
  int k = 15;
  if (ref_cap_fn(k) != 15) return 13;
  if (gv<1, 2>.a + gv<1, 2>.b != 3) return 14;
  if (gv<>.a + gv<>.b != 30) return 15;
  return 0;
}
