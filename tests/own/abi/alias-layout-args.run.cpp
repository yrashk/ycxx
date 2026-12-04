// #2163: function templates whose signatures name an alias template whose argument is a
// dependent `sizeof` or `alignof`, as libycxx's `__atomic_rep<_Vp>` does. The alias is
// transparent ([temp.alias]/2), so the signature mangles its expansion, the layout query as
// `X st <type> E` or `X at <type> E` (Itanium C++ ABI §5.1.6). The Clang peer only declares the
// templates, so its calls link against the specializations this object defines.
// PEER: alias-layout-args-peer.cpp
// EXIT: 0
template <unsigned long N> struct R {};
template <> struct R<1> { using type = signed char; };
template <> struct R<4> { using type = int; };
template <> struct R<8> { using type = long; };
template <class V> using Rep = typename R<sizeof(V)>::type;
template <class V> using Aligned = typename R<alignof(V)>::type;
template <unsigned long N> struct W { static constexpr unsigned long value = N; int pad; };
template <class V> using Width = W<sizeof(V)>;

template <class V> V from(Rep<V> r) { return static_cast<V>(r); }
template <class V> Rep<V> to(V v) { return static_cast<Rep<V>>(v); }
template <class V> Aligned<V> aligned(V v) { return static_cast<Aligned<V>>(v); }
template <class V> Width<V> width(V) { return {}; }

int peer();

int main() {
  if (from<int>(3) != 3 || from<char>(4) != 4 || from<double>(5) != 5.0) return 1;
  if (to(6) != 6 || to('\7') != 7 || to(8L) != 8) return 2;
  if (aligned(9) != 9 || aligned(10.0) != 10) return 3;
  if (width('a').value != 1 || width(1.0).value != 8) return 4;
  return peer();
}
