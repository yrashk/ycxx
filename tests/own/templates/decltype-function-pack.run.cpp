// #2576: `decltype(s)...`, where `s` is a function parameter pack, is a pack expansion over `s`
// ([temp.variadic]/5, [dcl.type.decltype]): each element is the declared type of that element of
// the pack. In a function template's body, a generic lambda's body (`auto... s`) and a lambda with
// its own template parameters alike. libycxx `ycxx/core/ranges_zip.hpp` uses it in
// `zip_view::size`.
template <class... T> struct tup {};
template <class... T> struct common { using type = int; };
template <class... T> constexpr int count = sizeof...(T);
template <class A, class B> constexpr bool same = false;
template <class A> constexpr bool same<A, A> = true;

template <class... T> int g(T... s) {
  using C = typename common<decltype(s)...>::type;
  return C(sizeof...(s));
}
template <class... T> auto types(T&&... s) { return tup<decltype(s)...>{}; }
template <class F> int call(F f) { return f(1, 2u); }
template <class... T> auto mixed(int head, T*... s) { return tup<decltype(head), decltype(s)..., char>{}; }

int main() {
  auto f = [](auto... s) { return count<decltype(s)...>; };
  auto h = [](const auto&... s) { return tup<decltype(s)...>{}; };
  auto k = []<class... U>(U... s) { return tup<decltype(s)...>{}; };
  int i = 0;
  if (f(1, 2L, 3u) != 3 || f() != 0) return 1;
  if (g(1, 2L, 3u) != 3) return 2;
  if (!same<decltype(types(i, 1)), tup<int&, int&&>>) return 3;
  if (!same<decltype(mixed(0, &i, "")), tup<int, int*, const char*, char>>) return 4;
  if (!same<decltype(h(1, 'c')), tup<const int&, const char&>>) return 5;
  if (!same<decltype(k(1L)), tup<long>>) return 6;
  if (call([](auto... s) { return count<decltype(s)...>; }) != 2) return 7;
  if (call([](auto... s) { return int(sizeof(tup<decltype(s + 1L)...>)); }) != 1) return 8;
  return 0;
}
