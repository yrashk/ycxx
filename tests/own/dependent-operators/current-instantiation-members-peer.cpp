// EXIT: 0
// The other side of current-instantiation-members.run.cpp, compiled by Clang: it calls the
// specializations the other side defined
// (_ZNK2cwILi3EE3addI1DEES_IXplL_ZNS0_5valueEEsrT_5valueEES3_ and
// _ZNK2cwILi4EE5equalI1DEES_IXeqL_ZNS0_5valueEEsrT_5valueEES3_), names GCC gives them too.
template <auto X> struct cw {
  static constexpr auto value = X;
  template <class R> auto add(R) const -> cw<(value + R::value)>;
  template <class R> auto equal(R) const -> cw<(value == R::value)>;
};
struct D { static constexpr int value = 4; };
int peer_check() {
  return decltype(cw<3>{}.add(D{}))::value == 7 && cw<4>{}.equal(D{}).value ? 0 : 2;
}
