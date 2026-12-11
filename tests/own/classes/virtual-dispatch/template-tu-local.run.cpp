// #1155 [basic.link]/4, [class.virtual], Itanium C++ ABI §5.2.3: a class template specialization
// for a type local to the unit (a closure type, a class in an unnamed namespace) is local to the
// unit too, and so are its virtual table and RTTI. Two such hierarchies in one unit each get
// their own table, and calls through a base reference reach the final overrider.
// EXIT: 0

namespace {
struct Tag {};
}

template <class F> struct Task {
  virtual ~Task() {}
  virtual int run() = 0;
  virtual int twice() { return 2 * run(); }
};
template <class F> struct Bound final : Task<F> {
  F f;
  explicit Bound(F g) : f(g) {}
  int run() override { return f(); }
};

struct Root {
  virtual ~Root() {}
  virtual int value() const { return 1; }
};
template <class T> struct Leaf : Root {
  int v;
  explicit Leaf(int x) : v(x) {}
  int value() const override { return v; }
};

template <class F> int through_root(F f) {
  Bound<F> b(f);
  Task<F>& t = b;
  return t.twice();
}

int main() {
  auto three = [] { return 3; };
  auto five = [] { return 5; };
  Bound<decltype(three)> a(three);
  Bound<decltype(five)> b(five);
  Task<decltype(three)>& ra = a;
  Task<decltype(five)>& rb = b;
  if (ra.run() != 3) return 1;
  if (rb.run() != 5) return 2;
  if (ra.twice() != 6 || rb.twice() != 10) return 3;
  if (through_root([] { return 7; }) != 14) return 4;
  Leaf<Tag> leaf(11);
  Leaf<decltype(three)> other(13);
  const Root& r1 = leaf;
  const Root& r2 = other;
  if (r1.value() != 11 || r2.value() != 13) return 5;
  return 0;
}
