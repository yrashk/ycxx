// The peer of member-class-template-of-template-outside.run.cpp: the same classes, and calls into
// the test's functions with the oracle's mangled names.
template <int P> struct L {
  using index = long;
  static constexpr int base = 10 * P;
  template <class E> class mapping;
  template <class E, int N = 2> struct Pair;
  template <class T> struct Box;
  L::mapping<int>* first = nullptr;
};
template <int P>
template <class E>
class L<P>::mapping {
public:
  static constexpr int padding = P;
  using extents_type = E;
  E e;
  index scale() const { return index(e) * base; }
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
template <int P>
template <class E, int N>
struct L<P>::Pair {
  E v[N];
  int size() const { return N + P; }
};

long use(L<1>::mapping<int> m);
int pair_size(const L<2>::Pair<char>& p);

int peer() { return int(use({4})) + pair_size({{0, 0}}); }
