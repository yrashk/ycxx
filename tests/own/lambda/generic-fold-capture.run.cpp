// [expr.prim.lambda.capture], [temp.variadic]: a generic lambda's fold over its own template
// parameter pack names the enclosing function's parameters, which a capture-default captures.
// The pack is bound only when the lambda is called, after the enclosing function's
// instantiation reads the fold, as std::tuple's `==` compares its elements.
// EXIT: 0
template <int... I> struct seq { int pad; };

template <class T>
bool all_equal(const T& t, const T& u) {
  return [&]<int... I>(seq<I...>) { return ((t[I] == u[I]) && ...); }(seq<0, 1, 2>{});
}
template <class T>
int weighted(const T& t, int w) {
  return [&]<int... I>(seq<I...>) { return (0 + ... + (t[I] * w)); }(seq<0, 1, 2>{});
}

int main() {
  int a[3] = {1, 2, 3}, b[3] = {1, 2, 3}, c[3] = {1, 2, 4};
  if (!all_equal(a, b) || all_equal(a, c)) return 1;
  return weighted(a, 2) == 12 ? 0 : 2;
}
