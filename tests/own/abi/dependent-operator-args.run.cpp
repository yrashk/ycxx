// #1748: function templates whose signatures hold an operator on value-dependent operands,
// mangled `X <expression> E` with the operator's <operator-name> (Itanium C++ ABI §5.1.6): a
// dependent qualified name is `sr <type> <name>`, and a named variable `L_Z <encoding> E`. The
// Clang peer only declares the templates, so its calls link against the specializations this
// object defines. Only forms where Clang and GCC agree, since the GCC oracle links this test
// with the Clang peer too: a placeholder parameter's default `decltype(X)` of the expression is
// `DT` in Clang and `Dt` in GCC (`dependent-operator-decltype-symbol` in
// docs/compatibility.toml), which tests/daemon/compatibility.py checks per mode.
// PEER: dependent-operator-args-peer.cpp
// EXIT: 0
template <int V> struct ci { static constexpr int value = V; };
template <auto X> struct cw { static constexpr auto value = X; };
struct C { static constexpr int value = 3; };
struct D { static constexpr long value = 4; };
struct P { static constexpr const int* value = &C::value; };
constexpr int g = 5;

template <class T> ci<T::value> a(T) { return {}; }
template <class T> auto b(T) -> ci<(+T::value)> { return {}; }
template <int N> ci<N + 1> c() { return {}; }
template <class T> cw<(-T::value)> neg(T) { return {}; }
template <class T> cw<(~T::value)> bits(T) { return {}; }
template <class T> cw<(!T::value)> no(T) { return {}; }
template <class T> cw<(&T::value)> addr(T) { return {}; }
template <class T> cw<(*T::value)> deref(T) { return {}; }
template <class L, class R> cw<(L::value + R::value)> add(L, R) { return {}; }
template <class L, class R> cw<(L::value < R::value)> less(L, R) { return {}; }
template <class L, class R> cw<(L::value && R::value)> both(L, R) { return {}; }
template <int N> cw<N * 2 + 1> linear() { return {}; }
template <class T> ci<(T::value + D::value)> member(T) { return {}; }
template <class T> ci<(T::value + g)> global(T) { return {}; }
template <class U> struct outer {
  template <class T> static ci<(T::value + U::value)> sum(T) { return {}; }
};

int peer();

int main() {
  if (a(C{}).value + b(C{}).value + c<2>().value != 9) return 1;
  if (neg(C{}).value != -3 || bits(C{}).value != ~3 || no(C{}).value) return 2;
  if (addr(C{}).value != &C::value || deref(P{}).value != 3) return 3;
  if (add(C{}, D{}).value != 7 || !less(C{}, D{}).value || !both(C{}, D{}).value) return 4;
  if (linear<5>().value != 11) return 5;
  if (member(C{}).value != 7 || global(C{}).value != 8 || outer<D>::sum(C{}).value != 7) return 6;
  return peer();
}
