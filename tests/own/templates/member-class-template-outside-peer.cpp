// The peer of member-class-template-outside.run.cpp: the same classes, and calls into the test's
// functions with the oracle's mangled names.
struct L {
  using index = long;
  static constexpr int base = 10;
  template <class E> class mapping;
  template <class E, int N = 2> struct Pair;
  L::mapping<int>* first = nullptr;
};
template <class E>
class L::mapping {
public:
  using extents_type = E;
  E e;
  index scale() const { return index(e) * base; }
  index twice() const;
  static int count;
};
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

long use(L::mapping<int> m);
int pair_size(const L::Pair<char>& p);
int bytes(ns::R::M<double> m);

int peer() { return int(use({4})) + pair_size({{0, 0}}) + bytes({2.0}); }
