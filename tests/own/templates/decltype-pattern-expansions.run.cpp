// #1819: a type pattern whose packs appear only inside `decltype` (`decltype(get<I>(u))...`,
// `decltype(I)...`) is a pack expansion ([temp.variadic]/5, [dcl.type.decltype]). In a function
// body, a generic lambda's body and a class template's member alias each specialization reads the
// pattern again, once per element. libycxx `ycxx/core/tuple.hpp` uses it in `__get_types`,
// `__tuple_cat_impl` and `make_from_tuple`.
template <class... T> struct tup {};
template <unsigned long... I> struct seq {};
struct P { int a; char b; };
template <unsigned long I> auto get(P p) {
  if constexpr (I == 0) return p.a;
  else return p.b;
}
template <class A, class B> constexpr bool same = false;
template <class A> constexpr bool same<A, A> = true;

template <class U, class S> struct G;
template <class U, unsigned long... I> struct G<U, seq<I...>> {
  using type = tup<decltype(get<I>(U{}))...>;
  using both = tup<decltype(get<I>(U{}))..., decltype(I)...>;
};
static_assert(same<G<P, seq<0, 1>>::type, tup<int, char>>);
static_assert(same<G<P, seq<1, 1, 0>>::type, tup<char, char, int>>);
static_assert(same<G<P, seq<>>::type, tup<>>);
static_assert(same<G<P, seq<1>>::both, tup<char, unsigned long>>);

template <class U, unsigned long... I> auto body(seq<I...>) {
  using T = tup<int, decltype(get<I>(U{}))..., char>;
  return T{};
}
static_assert(same<decltype(body<P>(seq<0, 1>{})), tup<int, int, char, char>>);
static_assert(same<decltype(body<P>(seq<>{})), tup<int, char>>);

template <class U> auto in_lambda() {
  return []<unsigned long... I>(seq<I...>) { return tup<decltype(get<I>(U{}))...>{}; }(seq<1, 0>{});
}
static_assert(same<decltype(in_lambda<P>()), tup<char, int>>);

template <class... U> auto promoted() { return tup<decltype(U{} + 1)...>{}; }
static_assert(same<decltype(promoted<char, double>()), tup<int, double>>);

template <unsigned long... I> auto with_values(seq<I...>, auto... xs) { return tup<decltype(xs + I)...>{}; }
static_assert(same<decltype(with_values(seq<0, 1>{}, 1, 2.0)), tup<unsigned long, double>>);

int main() {
  auto t = body<P>(seq<0>{});
  return same<decltype(t), tup<int, int, char>> ? 0 : 1;
}
