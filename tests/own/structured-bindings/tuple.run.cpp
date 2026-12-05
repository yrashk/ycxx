// #285. Tuple-like structured bindings ([dcl.struct.bind]/4): std::tuple_size<E> selects the
// protocol, a member get template is preferred to argument-dependent lookup of get, the
// hidden variable is an lvalue only when it is an lvalue reference, each binding is a
// reference of type Ti& or Ti&& to the get result, and decltype(name) is Ti.
using size_t = decltype(sizeof 0);

namespace std {
template <class T> struct tuple_size;
template <size_t I, class T> struct tuple_element;
}

template <class A, class B> constexpr bool same = false;
template <class A> constexpr bool same<A, A> = true;

namespace geo {
// A member get template: chosen over the free one below.
struct Point {
  int x, y, z;
  template <size_t I> int& get() & { return I == 0 ? x : I == 1 ? y : z; }
  template <size_t I> int&& get() && { return static_cast<int&&>(get<I>()); }
};
template <size_t I> int get(Point&) { return -1; }

// Only a free get, found by argument-dependent lookup; each value category has an overload.
struct Pair {
  int first;
  long second;
};
int lvalue_gets, xvalue_gets;
template <size_t I> auto& get(Pair& p) {
  ++lvalue_gets;
  if constexpr (I == 0) return p.first;
  else return p.second;
}
template <size_t I> auto&& get(Pair&& p) {
  ++xvalue_gets;
  if constexpr (I == 0) return static_cast<int&&>(p.first);
  else return static_cast<long&&>(p.second);
}

// A get returning by value: each binding is an rvalue reference that extends a temporary.
struct Counter {
  int base;
};
template <size_t I> int get(const Counter& c) { return c.base + int(I); }

// A reference element type: decltype(name) is the reference.
struct Refs {
  int* target;
};
template <size_t> int& get(const Refs& r) { return *r.target; }

// A get that is not a template with a leading constant parameter does not count as a member.
struct Holder {
  int value;
  int get() const { return value; }
};
template <size_t> int get(const Holder& h) { return h.value * 2; }
}

namespace std {
template <> struct tuple_size<geo::Point> { static constexpr size_t value = 3; };
template <size_t I> struct tuple_element<I, geo::Point> { using type = int; };
template <> struct tuple_size<geo::Pair> { static constexpr size_t value = 2; };
template <> struct tuple_element<0, geo::Pair> { using type = int; };
template <> struct tuple_element<1, geo::Pair> { using type = long; };
template <> struct tuple_size<geo::Counter> { static constexpr int value = 2; };
template <size_t I> struct tuple_element<I, geo::Counter> { using type = int; };
template <> struct tuple_size<geo::Refs> { static constexpr size_t value = 1; };
template <> struct tuple_element<0, geo::Refs> { using type = int&; };
template <> struct tuple_size<geo::Holder> { static constexpr size_t value = 1; };
template <> struct tuple_element<0, geo::Holder> { using type = int; };
}

int loads;
geo::Pair& load(geo::Pair& p) {
  ++loads;
  return p;
}

// A dependent initializer is bound when the template is instantiated.
template <class T> long sum(T value) {
  auto [a, b] = value;
  return a + b;
}
template <class T> struct Box {
  T held;
  long twice() {
    auto& [a, b] = held;
    a *= 2;
    b *= 2;
    return a + b;
  }
};

int main() {
  geo::Point point{1, 2, 3};
  auto& [x, y, z] = point;
  static_assert(same<decltype(x), int>);
  if (&x != &point.x || &y != &point.y || &z != &point.z) return 1;
  y = 20;
  if (point.y != 20) return 2;
  auto [cx, cy, cz] = point;  // the hidden copy is an xvalue: get() &&
  cz = 30;
  if (cx != 1 || cy != 20 || cz != 30 || point.z != 3) return 3;

  geo::Pair pair{4, 5};
  auto& [first, second] = load(pair);
  static_assert(same<decltype(first), int> && same<decltype(second), long>);
  if (loads != 1 || geo::lvalue_gets != 2 || geo::xvalue_gets != 0) return 4;
  if (&first != &pair.first || &second != &pair.second) return 5;
  second = 50;
  if (pair.second != 50) return 6;
  auto [copy_first, copy_second] = load(pair);
  if (loads != 2 || geo::lvalue_gets != 2 || geo::xvalue_gets != 2) return 7;
  copy_first = 40;
  if (pair.first != 4 || copy_second != 50) return 8;
  auto&& [moved_first, moved_second] = geo::Pair{6, 7};
  if (geo::xvalue_gets != 4 || moved_first != 6 || moved_second != 7) return 9;

  auto [c0, c1] = geo::Counter{10};
  static_assert(same<decltype(c0), int>);
  if (c0 != 10 || c1 != 11) return 10;
  c1 = 12;
  if (c1 != 12) return 11;

  int target = 13;
  auto [ref] = geo::Refs{&target};
  static_assert(same<decltype(ref), int&>);
  ref = 14;
  if (target != 14) return 12;

  auto [doubled] = geo::Holder{8};
  if (doubled != 16) return 13;

  if (sum(geo::Pair{20, 22}) != 42) return 14;
  Box<geo::Pair> box{{3, 4}};
  if (box.twice() != 14 || box.held.first != 6 || box.held.second != 8) return 15;

  geo::Pair pairs[] = {{1, 2}, {3, 4}};
  long total = 0;
  for (auto& [key, value] : pairs) {
    value += key;
    total += value;
  }
  if (total != 10 || pairs[1].second != 7) return 16;
  for (auto [key, value] : pairs) total += key * value;
  if (total != 34) return 17;
  int rows[2][2] = {{1, 2}, {3, 4}};
  for (auto [left, right] : rows) total += left - right;
  if (total != 32) return 18;
}
