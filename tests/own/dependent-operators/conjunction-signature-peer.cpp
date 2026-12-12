// The other side of conjunction-signature.run.cpp, compiled by Clang: it calls the specializations
// the other side defined (_Z1fIlE2icIXaant4sameIT_iEnt5smallIS1_EEES1_,
// _Z1fIcE2icIXaant4sameIT_iEnt5smallIS1_EEES1_,
// _Z1gIlE2icIXaaaa4sameIT_lE5smallIS1_Ent4sameIS1_cEEES1_), the names GCC gives them too.
template <bool B> struct ic { static constexpr bool value = B; };
template <class T, class U> inline constexpr bool same = __is_same(T, U);
template <class T> inline constexpr bool small = sizeof(T) < 4;
template <class T> ic<!same<T, int> && !small<T>> f(T);
template <class T> ic<same<T, long> && small<T> && !same<T, char>> g(T);
int peer_check() {
  f(1L);
  f('c');
  g(1L);
  return 0;
}
