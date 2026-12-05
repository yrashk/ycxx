// #340 item 1: the specializations of a member class template of a non-template class are named
// `O::M<args>` in the Itanium ABI's nested-name (§5.1.5): `N1O1MIiEE`. The peer, compiled by
// the oracle, calls the functions and members this test defines with those types.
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

int take(O::M<int>& m) { return m.get(); }
int nest(const O::M<O::M<char>>& m) { return m.u.get(); }
long pair(O::Pair<int, long> p) { return p.u + p.v; }
template <class T> int deduce(O::M<T> m) { return int(m.u) * 2; }

int peer();
int main() {
  O::M<int> m{2};
  if (take(m) != 3 || O::M<int>::count != 7) return 1;
  O::M<O::M<char>> n{{'\x04'}};
  if (nest(n) != 5 || pair({1, 2}) != 3 || deduce(O::M<short>{4}) != 8) return 2;
  return peer();
}
