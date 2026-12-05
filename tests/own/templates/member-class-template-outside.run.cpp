// #340: a member class template of a class that is not a template, declared in the class and
// defined outside it ([temp.mem]/1, [class.pre]/3), as libycxx's <mdspan> defines
// `layout_left::mapping`. The definition sees its own parameters and its class's members; a
// specialization named before the definition is the same class. The peer, compiled by the
// oracle, checks the mangled names (`N1L7mappingIiEE`) and the layout.
// PEER: member-class-template-outside-peer.cpp
// EXIT: 0
struct L {
  using index = long;
  static constexpr int base = 10;
  template <class E> class mapping;
  template <class E, int N = 2> struct Pair;
  L::mapping<int>* first = nullptr;  // named before its definition
};

template <class E>
class L::mapping {
public:
  using extents_type = E;
  E e;
  index scale() const { return index(e) * base; }  // the members of L, unqualified
  index twice() const;
  static int count;
};
template <class E> L::index L::mapping<E>::twice() const { return scale() * 2; }
template <class E> int L::mapping<E>::count = 3;

template <class E, int N>
struct L::Pair {
  E v[N];
  int size() const { return N; }
};

namespace ns {
struct R {
  template <class T> struct M;
};
template <class T> struct R::M {
  T t;
  int bytes() const { return sizeof(T); }
};
}  // namespace ns

long use(L::mapping<int> m) { return m.scale() + m.twice(); }
int pair_size(const L::Pair<char>& p) { return p.size() + p.v[1]; }
int bytes(ns::R::M<double> m) { return m.bytes(); }
int peer();

int main() {
  L l;
  L::mapping<int> m{4};
  l.first = &m;
  if (l.first->scale() != 40 || m.twice() != 80 || L::mapping<int>::count != 3) return 1;
  L::mapping<int>::extents_type e = 5;
  if (e != 5) return 2;
  L::Pair<char> p{{1, 2}};
  if (pair_size(p) != 4 || sizeof(L::Pair<int, 3>) != 3 * sizeof(int)) return 3;
  if (bytes({1.0}) != 8) return 4;
  return peer() == 120 + 2 + 8 ? 0 : 5;
}
