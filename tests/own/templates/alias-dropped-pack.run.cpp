// #2575: a pack expansion whose pattern names its pack only as an argument of an alias template
// that drops it (`repeat<T, I>...`) expands over that pack ([temp.alias]/2, [temp.variadic]/5):
// in a class member's initializer, a variable template's initializer and partial specialization,
// a member alias, a concept-id, a function body, a lambda and a function's parameter list alike.
// libycxx `ycxx/core/ranges_zip.hpp` uses it in `__repeat_regular_invocable_v` and
// `__repeat_invoke_result`.
template <class T, unsigned> using repeat = T;
template <class T, class> using repeat_type = T;
template <class... A> constexpr int count = sizeof...(A);
template <class... A> struct tup {};
template <unsigned... I> struct seq {};
template <class A, class B> constexpr bool same = false;
template <class A> constexpr bool same<A, A> = true;
template <class... A> concept all_int = (same<A, int> && ...);

template <class T, unsigned... I> struct S {
  static constexpr int value = count<repeat<T, I>...>;
  static constexpr bool ints = all_int<repeat<T, I>...>;
  using type = tup<repeat<T, I>...>;
  int member = count<repeat<T, I>..., char>;
};
static_assert(S<int, 0, 1, 2>::value == 3);
static_assert(S<int>::value == 0);
static_assert(S<int, 4, 5>::ints && !S<long, 4>::ints);
static_assert(same<S<char, 1, 1>::type, tup<char, char>>);

template <class T, unsigned... I> constexpr int v = count<repeat<T, I>...>;
static_assert(v<int, 0, 1, 2> == 3 && v<int> == 0);

template <class T, class Seq> constexpr bool w = false;
template <class T, unsigned... I> constexpr bool w<T, seq<I...>> = all_int<repeat<T, I>...> && sizeof...(I) == 2;
static_assert(w<int, seq<0, 1>> && !w<long, seq<0, 1>> && !w<int, seq<0>>);

template <class T, class... U> constexpr int by_type = count<repeat_type<T, U>...>;
static_assert(by_type<int, char, long, void> == 3);

template <class T, unsigned... I> int f() { return count<repeat<T, I>...>; }
template <class T, unsigned... I> auto g() { return [] { return tup<repeat<T, I>..., T>{}; }(); }
static_assert(same<decltype(g<int, 7, 8>()), tup<int, int, int>>);

template <class T, unsigned... I> int params(repeat<T, I>... xs) { return (0 + ... + xs); }

int main() {
  S<int, 3> s;
  if (s.member != 2) return 1;
  if (f<int, 0, 1, 2>() != 3 || f<int>() != 0) return 2;
  if (params<int, 0, 1, 2>(1, 2, 3) != 6) return 3;
  return 0;
}
