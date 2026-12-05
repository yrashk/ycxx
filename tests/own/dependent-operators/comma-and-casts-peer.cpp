// The other side of comma-and-casts.run.cpp, compiled by Clang: it calls the specializations
// the other side defined (_Z1cI1WE2icIXcmcvvsrT_5valueLi2EEES2_,
// _Z1dI1WE2icIXcmsrT_5valueplsrS2_5valueLi1EEES2_, _Z1eI1WE2icIXmlcvisrT_5valueLi3EEES2_), the
// names GCC gives them too.
template <int N> struct ic { static constexpr int value = N; };
struct W { static constexpr int value = 4; };
template <class T> ic<((void)T::value, 2)> c(T);
template <class T> ic<(T::value, T::value + 1)> d(T);
template <class T> ic<(int)T::value * 3> e(T);
int peer_check() {
  c(W{});
  d(W{});
  e(W{});
  return 0;
}
