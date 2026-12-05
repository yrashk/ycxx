// #2646: `!is_ref_v<Inner>`, where `Inner` is a decltype-dependent type, as a class template
// member's non-type template argument ([temp.dep.constexpr], [temp.arg.nontype],
// [dcl.type.decltype]). Its value is known when the class is instantiated, as the value of
// `is_ref_v<Inner>` without the `!` is. libycxx `ycxx/core/ranges_join.hpp` uses it in
// `join_view`'s iterator.
template <class T> constexpr bool is_ref_v = false;
template <class T> constexpr bool is_ref_v<T&> = true;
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
  cache<!is_ref_v<Inner>, int> c;                         // a data member
  cache<!!is_ref_v<Inner>, int> twice;                    // two negations
  cache<!(is_ref_v<Inner>), int> parenthesized;
  cache<!is_ref_v<decltype(*declval<V&>())>, int> direct;  // the decltype written in place
  static constexpr cache<!is_ref_v<Inner>, long> shared{};  // a static data member
  cache<!is_ref_v<Inner>, char> get() const { return {}; }   // a member function's return type
};

static_assert(!decltype(J<int*>::c)::cached);
static_assert(decltype(J<proxy>::c)::cached);
static_assert(decltype(J<int*>::twice)::cached);
static_assert(!decltype(J<proxy>::twice)::cached);
static_assert(!decltype(J<int*>::parenthesized)::cached);
static_assert(decltype(J<proxy>::direct)::cached);
static_assert(!J<int*>::shared.cached && J<proxy>::shared.cached);
static_assert(decltype(J<proxy>{}.get())::cached && !decltype(J<int*>{}.get())::cached);

int main() {
  J<int*> j{};
  J<proxy> k{};
  return j.c.t + k.c.t;
}
