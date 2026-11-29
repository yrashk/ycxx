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
int h(A... args) {
  int x(args...);
  return x;
}

int main() {
  if (f(1, 2) != 3) return 1;
  if (f() != 30) return 2;
  if (g(4, 5) != 9) return 3;
  if (g() != 0) return 4;
  if (h(7) != 7) return 5;
  if (h() != 0) return 6;
  return 0;
}
