// CHECKS: decltype-r peer-check
#include "../coverage-checks.h"
// #1775: an unqualified static data member of the current instantiation whose value is dependent
// ([temp.dep.constexpr]/2.3), as a template argument or an operator's operand: in a data member's
// type (libycxx `ranges::subrange::__size_`, `ycxx/core/ranges_subrange.hpp`) and in a member
// template's signature (`constant_wrapper::operator=`, `ycxx/core/constant_wrapper.hpp`). In the
// template it is the member named through its class; in a specialization, that specialization's
// member, whose symbol is `L_Z <encoding> E` (`L_ZNS0_5valueEE`, as Clang and GCC write it).
// The peer, compiled by Clang, calls the member template specializations this side defines.
// PEER: current-instantiation-members-peer.cpp
template <auto X> struct cw {
  static constexpr auto value = X;
  template <class R> auto add(R) const -> cw<(value + R::value)> { return {}; }
  template <class R> auto equal(R) const -> cw<(value == R::value)>;
};
template <auto X> template <class R> auto cw<X>::equal(R) const -> cw<(value == R::value)> {
  return {};
}
struct D { static constexpr int value = 4; };
template <class S, bool B> struct sz { S v = B; };
template <class I> struct sub {
  static constexpr bool St = sizeof(I) == 4;
  sz<unsigned long, St> m;
  sz<unsigned long, (St)> m2;
  sz<unsigned long, !St> m3;
  static sz<int, St> f() { return {}; }
};
static_assert(__is_same(decltype(sub<int>::m), sz<unsigned long, true>));
static_assert(__is_same(decltype(sub<char>::m3), sz<unsigned long, true>));
static_assert(__is_same(decltype(sub<char>::f()), sz<int, false>));
int peer_check();
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  auto r = cw<3>{}.add(D{});
  auto e = cw<4>{}.equal(D{});
  sub<int> s;
  sub<char> c;
  checks.fail_if("decltype-r", (decltype(r)::value != 7 || !e.value || s.m.v + s.m2.v + c.m3.v != 3 || sub<int>::f().v != 1) ? true : false);
  const int final_status = peer_check();
  checks.check("peer-check", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
