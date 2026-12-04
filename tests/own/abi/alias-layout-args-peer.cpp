// The other side of alias-layout-args.run.cpp, compiled by Clang: declarations only, so every
// call below names a specialization defined by the test's object.
template <unsigned long N> struct R {};
template <> struct R<1> { using type = signed char; };
template <> struct R<4> { using type = int; };
template <> struct R<8> { using type = long; };
template <class V> using Rep = typename R<sizeof(V)>::type;
template <class V> using Aligned = typename R<alignof(V)>::type;
template <unsigned long N> struct W { static constexpr unsigned long value = N; int pad; };
template <class V> using Width = W<sizeof(V)>;

template <class V> V from(Rep<V> r);
template <class V> Rep<V> to(V v);
template <class V> Aligned<V> aligned(V v);
template <class V> Width<V> width(V);

int peer() {
  if (from<int>(3) != 3 || from<char>(4) != 4 || from<double>(5) != 5.0) return 11;
  if (to(6) != 6 || to('\7') != 7 || to(8L) != 8) return 12;
  if (aligned(9) != 9 || aligned(10.0) != 10) return 13;
  if (width('a').value != 1 || width(1.0).value != 8) return 14;
  return 0;
}
