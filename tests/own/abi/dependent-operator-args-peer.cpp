// The other side of dependent-operator-args.run.cpp, compiled by Clang: declarations only, so
// every call below names a specialization defined by the test's object.
template <int V> struct ci { static constexpr int value = V; };
template <auto X, class = decltype(X)> struct cw { static constexpr auto value = X; };
struct C { static constexpr int value = 3; };
struct D { static constexpr long value = 4; };
struct P { static constexpr const int* value = &C::value; };
constexpr int g = 5;

template <class T> ci<T::value> a(T);
template <class T> auto b(T) -> ci<(+T::value)>;
template <int N> ci<N + 1> c();
template <class T> cw<(-T::value)> neg(T);
template <class T> cw<(~T::value)> bits(T);
template <class T> cw<(!T::value)> no(T);
template <class T> cw<(&T::value)> addr(T);
template <class T> cw<(*T::value)> deref(T);
template <class L, class R> cw<(L::value + R::value)> add(L, R);
template <class L, class R> cw<(L::value < R::value)> less(L, R);
template <class L, class R> cw<(L::value && R::value)> both(L, R);
template <int N> cw<N * 2 + 1> linear();
template <class T> ci<(T::value + D::value)> member(T);
template <class T> ci<(T::value + g)> global(T);
template <class U> struct outer {
  template <class T> static ci<(T::value + U::value)> sum(T);
};

int peer() {
  if (a(C{}).value + b(C{}).value + c<2>().value != 9) return 11;
  if (neg(C{}).value != -3 || bits(C{}).value != ~3 || no(C{}).value) return 12;
  if (addr(C{}).value != &C::value || deref(P{}).value != 3) return 13;
  if (add(C{}, D{}).value != 7 || !less(C{}, D{}).value || !both(C{}, D{}).value) return 14;
  if (linear<5>().value != 11) return 15;
  if (member(C{}).value != 7 || global(C{}).value != 8 || outer<D>::sum(C{}).value != 7) return 16;
  return 0;
}
