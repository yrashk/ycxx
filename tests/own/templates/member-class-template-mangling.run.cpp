// CHECKS: take nest both peer
#include "../coverage-checks.h"
// #340: the specializations of a member class template are named `O::M<args>` in the Itanium
// ABI's nested-name (§5.1.5): `N1O1MIiEE`, and a class template's `N5OuterIlE2InIcEE`. The
// peer, compiled by the oracle, calls the functions and members this test defines with those
// types.
// PEER: member-class-template-mangling-peer.cpp
// EXIT: 0
struct O {
  template <class U>
  struct M {
    U u;
    int get() const { return int(u) + 1; }
    static int count;
  };
  template <class U, class V>
  struct Pair {
    U u;
    V v;
  };
};
template <class U> int O::M<U>::count = 7;

template <class T>
struct Outer {
  template <class U>
  struct In {
    T t;
    U u;
    int sum() const { return int(t) + int(u); }
  };
};

int take(O::M<int>& m) { return m.get(); }
int nest(const O::M<O::M<char>>& m) { return m.u.get(); }
long pair(O::Pair<int, long> p) { return p.u + p.v; }
template <class T> int deduce(O::M<T> m) { return int(m.u) * 2; }
int both(Outer<long>::In<char>& m) { return m.sum(); }

int peer();
using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  O::M<int> m{2};
  checks.fail_if("take", (take(m) != 3 || O::M<int>::count != 7) ? true : false);
  O::M<O::M<char>> n{{'\x04'}};
  checks.fail_if("nest", (nest(n) != 5 || pair({1, 2}) != 3 || deduce(O::M<short>{4}) != 8) ? true : false);
  Outer<long>::In<char> b{2, '\x05'};
  checks.fail_if("both", (both(b) != 7) ? true : false);
  const int final_status = peer();
  checks.check("peer", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
