// The other side of mangle.run.cpp, compiled by Clang: the same declarations, calling the
// specializations the other side defined (_Z5twiceIiEiT_, _Z5smallITk5SmalliEiT_,
// _Z3sumIJiiEEiDpT_, _ZNK1S1fIdEEiT_, _ZNK1WIiE3addIlEEiT_).
template <class T> concept Small = sizeof(T) <= 4;
int twice(auto x);
int small(Small auto x);
int sum(auto... xs);
struct S {
  int f(auto x) const;
};
template <class C> struct W {
  C add(auto x) const;
};
int peer_check() {
  if (twice(4) != 8 || small(5) != 5 || sum(3, 4) != 7 || S().f(2.0) != 6 || W<int>().add(2L) != 3) return 2;
  return 0;
}
