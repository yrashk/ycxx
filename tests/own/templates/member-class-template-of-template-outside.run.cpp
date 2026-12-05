// #340: a member class template of a class template, declared in the class and defined outside
// it after both template-heads ([temp.mem]/1, [temp.mem.class]), as libycxx's <mdspan> defines
// `layout_left_padded<P>::mapping`. The definition sees both heads' parameters and the class's
// members; its members are defined outside both classes after both heads, a member template
// after three. Each specialization of the class has its own member template. The peer, compiled
// by the oracle, checks the mangled names (`N1LILi1EE7mappingIiEE`) and the layout.
// PEER: member-class-template-of-template-outside-peer.cpp
// EXIT: 0
template <int P> struct L {
  using index = long;
  static constexpr int base = 10 * P;
  template <class E> class mapping;
  template <class E, int N = 2> struct Pair;
  template <class T> struct Box;
  L::mapping<int>* first = nullptr;  // named before its definition
};

template <int P>
template <class E>
class L<P>::mapping {
public:
  static constexpr int padding = P;
  using extents_type = E;
  E e;
  index scale() const { return index(e) * base; }  // the members of L<P>, unqualified
  index twice() const;
  template <class S> index plus(S s) const;
  static int count;
  // Its friends, as `layout_left_padded<P>::mapping`'s.
  friend bool operator==(const mapping& a, const mapping& b) { return a.e == b.e; }
  template <class O>
    requires(O::padding == P)
  friend long convert(const mapping& a, const O& o) {
    return a.e + o.e + P;
  }
};
template <int P> template <class E> typename L<P>::index L<P>::mapping<E>::twice() const { return scale() * 2; }
template <int P>
template <class E>
template <class S>
typename L<P>::index L<P>::mapping<E>::plus(S s) const {
  return e + s + padding;
}
template <int P> template <class E> int L<P>::mapping<E>::count = 3 + P;

template <int P>
template <class E, int N>
struct L<P>::Pair {
  E v[N];
  int size() const { return N + P; }
};

// Its constructor and destructor, defined outside both classes.
int destroyed = 0;
template <int P>
template <class T>
struct L<P>::Box {
  T t;
  explicit Box(T v);
  ~Box();
};
template <int P> template <class T> L<P>::Box<T>::Box(T v) : t(v + P) {}
template <int P> template <class T> L<P>::Box<T>::~Box() { ++destroyed; }

long use(L<1>::mapping<int> m) { return m.scale() + m.twice(); }
int pair_size(const L<2>::Pair<char>& p) { return p.size() + p.v[1]; }
int peer();

int main() {
  L<1> l;
  L<1>::mapping<int> m{4};
  l.first = &m;
  if (l.first->scale() != 40 || m.twice() != 80 || L<1>::mapping<int>::count != 4) return 1;
  L<3>::mapping<short> s{2};
  if (s.scale() != 60 || s.plus(5) != 10 || L<3>::mapping<short>::padding != 3) return 2;
  L<1>::mapping<int>::extents_type e = 5;
  if (e != 5 || sizeof(L<2>::mapping<char>) != 1) return 3;
  L<2>::Pair<char> p{{1, 2}};
  if (pair_size(p) != 6 || sizeof(L<1>::Pair<int, 3>) != 3 * sizeof(int)) return 4;
  L<1>::mapping<int> m2{4};
  L<1>::mapping<char> c{1};
  if (!(m == m2) || m == L<1>::mapping<int>{5} || convert(m, c) != 6) return 5;
  {
    L<2>::Box<int> b(5);
    if (b.t != 7) return 6;
  }
  if (destroyed != 1) return 7;
  return peer() == 120 + 4 ? 0 : 8;
}
