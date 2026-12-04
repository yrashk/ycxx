// #1724 item 4: in direct-initialization a constructor's argument converts through a user-defined
// conversion, a conversion function of the argument's class included ([over.match.ctor],
// [over.best.ics]/4). The copy constructor takes `view(s)` through `s.operator view()`, as libycxx's
// `basic_string_view<C, T>(str)` does; copy-initialization of a class template specialization uses
// the conversion function when no converting constructor initializes it ([over.match.copy]).
// EXIT: 0
template <class T>
struct type_identity {
  using type = T;
};
template <class T>
using type_identity_t = typename type_identity<T>::type;

// The class template shape: view<C>, a source with `operator view<C>()`, and an `==` whose second
// operand is non-deduced, as libycxx's basic_string_view and basic_string have.
template <class C>
struct view {
  const C* p;
  constexpr view() : p(nullptr) {}
  constexpr view(const view&) = default;
  constexpr view(const C* s) : p(s) {}
  template <class It>
    requires(sizeof(It) == 0)
  constexpr view(It, It) : p(nullptr) {}
};
template <class C>
constexpr bool operator==(view<C> a, type_identity_t<view<C>> b) {
  return a.p == b.p;
}
template <class C>
struct text {
  const C* p;
  constexpr operator view<C>() const noexcept { return view<C>(p); }
};
template <class C>
constexpr bool operator==(const text<C>& a, const text<C>& b) {
  return view<C>(a) == view<C>(b);
}
template <class C>
constexpr bool operator==(const text<C>& a, const C* b) {
  return view<C>(a) == view<C>(b);
}

// Plain classes.
struct V {
  int v;
  V(const V&) = default;
  explicit V(int x) : v(x) {}
};
struct S {
  int v;
  operator V() const { return V(v); }
};
struct I {
  operator int() const { return 2; }
};
struct B {
  int v;
  B(int x) : v(x) {}
};

const char hello[] = "hello";
const char other[] = "other";

bool takes(const view<char>& v) { return v.p == hello; }

int main() {
  S s{4};
  V v(s);
  if (v.v != 4) return 1;
  I i;
  B b(i);
  if (b.v != 2) return 2;
  text<char> t{hello};
  view<char> direct(t);
  if (direct.p != hello) return 3;
  view<char> copied = t;
  if (copied.p != hello) return 4;
  if (!takes(t)) return 5;
  if (!(direct == t)) return 6;
  text<char> u{hello}, w{other};
  if (!(t == u) || t == w) return 7;
  if (!(t == hello) || t == other) return 8;
  static_assert(text<char>{hello} == text<char>{hello});
  return 0;
}
