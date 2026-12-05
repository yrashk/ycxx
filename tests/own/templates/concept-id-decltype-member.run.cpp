// #2653: a concept-id over a decltype-dependent type as a class template member's non-type template
// argument ([temp.dep.constexpr], [temp.arg.nontype], [dcl.type.decltype]). Its value is known
// when the class is instantiated, as a variable template-id's is.
template <class T> constexpr bool is_ref_v = false;
template <class T> constexpr bool is_ref_v<T&> = true;
template <class T> concept reference = is_ref_v<T>;
template <class T, class U> concept same = __is_same(T, U);
template <class T> T&& declval();
template <bool B, class T> struct cache {
  static constexpr bool cached = B;
  T t;
};
struct proxy {
  int operator*() const { return 7; }
};

template <class V> struct J {
  using Inner = decltype(*declval<V&>());
  cache<reference<Inner>, int> c;                                  // a data member
  cache<reference<decltype(*declval<V&>())>, int> direct;           // the decltype written in place
  cache<same<Inner, int>, int> two;                                 // a concept with two parameters
  cache<!reference<Inner>, int> negated;                            // negated (#2646)
  static constexpr cache<reference<Inner>, long> shared{};          // a static data member
  cache<reference<Inner>, char> get() const { return {}; }          // a member function's return type
  template <class U> cache<reference<Inner>, U> as(U) const { return {}; }  // a member function template's
};

static_assert(decltype(J<int*>::c)::cached);
static_assert(!decltype(J<proxy>::c)::cached);
static_assert(decltype(J<int*>::direct)::cached);
static_assert(!decltype(J<int*>::two)::cached && decltype(J<proxy>::two)::cached);
static_assert(!decltype(J<int*>::negated)::cached && decltype(J<proxy>::negated)::cached);
static_assert(J<int*>::shared.cached && !J<proxy>::shared.cached);
static_assert(decltype(J<int*>{}.get())::cached && !decltype(J<proxy>{}.get())::cached);
static_assert(decltype(J<int*>{}.as(1L))::cached && !decltype(J<proxy>{}.as(1L))::cached);

int main() {
  J<int*> j{};
  J<proxy> k{};
  return j.c.t + k.c.t;
}
