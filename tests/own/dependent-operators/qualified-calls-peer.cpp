// EXIT: 0
// The other side of qualified-calls.run.cpp, compiled by Clang: it calls the specializations the
// other side defined (_Z1fI1REiP2bcIXltclsrT_3minEclsrS2_3maxEEE, _Z1gI1REiP2icIXclsrT_2sqLi3EEEE).
template <bool B> struct bc { static constexpr bool value = B; };
template <int N> struct ic { static constexpr int value = N; };
struct R {
  static constexpr unsigned min() { return 0; }
  static constexpr unsigned max() { return 9; }
  static constexpr int sq(int x) { return x * x; }
};
template <class G> int f(bc<(G::min() < G::max())>*);
template <class G> int g(ic<G::sq(3)>*);
int peer_check() {
  bc<true>* p = nullptr;
  ic<9>* q = nullptr;
  return f<R>(p) == 1 && g<R>(q) == 2 ? 0 : 2;
}
