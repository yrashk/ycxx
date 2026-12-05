// #295, [temp.dep.candidate], [temp.point]: a class template specialization's defaulted
// comparisons find the subobject comparisons declared after the template but before the point
// of instantiation, by argument-dependent lookup: a hidden friend and a namespace-scope function.
template <class T> struct Pair {
  T first;
  bool operator==(const Pair&) const = default;
};

namespace a {
struct Friend {
  int v;
  friend bool operator==(const Friend& x, const Friend& y) { return x.v % 10 == y.v % 10; }
};
}  // namespace a

namespace b {
struct Free {
  int v;
};
bool operator==(const Free& x, const Free& y) { return x.v / 10 == y.v / 10; }
}  // namespace b

int main() {
  const Pair<a::Friend> f1{{3}}, f2{{13}}, f3{{4}};
  const Pair<b::Free> g1{{21}}, g2{{25}}, g3{{31}};
  if (!(f1 == f2) || f1 == f3) return 1;
  if (!(g1 == g2) || g1 == g3) return 2;
  if (f1 != f2 || g1 != g2) return 3;
  return 0;
}
