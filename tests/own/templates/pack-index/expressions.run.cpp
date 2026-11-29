// #297: pack-index-expressions `p...[I]` ([expr.prim.pack.index]) in bodies: of function
// parameter packs (also through a reference pack, as an lvalue, in lambdas capturing by copy and
// by reference, beside an expansion of the same pack) and of non-type template parameter packs
// (as a static member's initializer, a variable template's, a template argument). The index is
// a literal, a template parameter, `sizeof...` arithmetic, a constexpr local, an enumerator or
// an element of another pack that an enclosing fold expands. Statements that begin with one are
// expressions, beside a declaration whose type is a pack-index-specifier.
// EXIT: 0
template <class T, T... V> struct seq {};
template <unsigned long I, class T, T... V> constexpr T get(seq<T, V...>) noexcept { return V...[I]; }
template <int I, class... Ts> auto at(Ts... ts) { return ts...[I]; }
template <class... Ts> auto& first(Ts&... ts) { return ts...[0]; }
template <int... V> struct X { static constexpr int first = V...[0]; };
template <auto... Vs> constexpr auto last = Vs...[sizeof...(Vs) - 1];
template <class... Ts> int lam(Ts... ts) { return [=] { return ts...[1]; }(); }
template <class... Ts> int lam_ref(Ts... ts) { return [&] { return ts...[1]; }(); }
template <class... Ts> auto decl(Ts&&... ts) {
  decltype(ts...[0]) r = static_cast<decltype(ts...[0])>(ts...[0]);
  return r;
}
template <class... Ts> int local(Ts... ts) { constexpr unsigned long k = 1; return ts...[k] + ts...[(0)]; }
template <int... V> int targ() { return X<V...[1]>::first; }
enum E { zero, one };
template <class... Ts> int en(Ts... ts) { return ts...[one]; }
int g(int a, int b, int c) { return a * 100 + b * 10 + c; }
template <class... Ts> int beside(Ts... ts) { return g(ts...[1], ts...); }
template <int... Is> struct S {
  template <class... Ts> static int f(Ts... ts) { return (ts...[Is] + ... + 0); }
  template <class... Ts> static int h(Ts... ts) { return (0 + ... + (ts...[Is] * Is)); }
};
template <int... Vs, int... Is> int values(seq<int, Vs...>, seq<int, Is...>) { return ((Vs...[Is] * 10) + ...); }
template <class... Ts> int statements(Ts&... ts) {
  ts...[0] = 5;
  ts...[1]++;
  ts...[0] += ts...[1];
  Ts...[0] local = ts...[0];
  (void)ts...[1];
  return local;
}

int main() {
  static_assert(get<1>(seq<int, 4, 5, 6>{}) == 5);
  if (get<2>(seq<char, 'a', 'b', 'c'>{}) != 'c') return 1;
  if (at<1>(1, 2.5, 'c') != 2.5) return 2;
  int a = 1, b = 2;
  first(a, b) = 7;
  if (a != 7) return 3;
  static_assert(X<3, 4>::first == 3);
  static_assert(last<1, 'c', 7L> == 7L);
  if (lam(1, 2, 3) != 2 || lam_ref(1, 5, 3) != 5) return 4;
  if (decl(4, 5) != 4 || local(1, 2) != 3 || targ<5, 6>() != 6 || en(8, 9) != 9) return 5;
  if (beside(1, 2) != 212) return 6;
  if (S<2, 0>::f(1, 10, 100) != 101 || S<1, 2>::h(1, 10, 100) != 210) return 7;
  if (values(seq<int, 3, 4, 5>{}, seq<int, 2, 2>{}) != 100) return 8;
  int c = 0, d = 1;
  if (statements(c, d) != 7 || c != 7 || d != 2) return 9;
  return 0;
}
