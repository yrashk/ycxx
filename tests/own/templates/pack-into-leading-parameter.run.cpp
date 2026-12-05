// #2577: a pack expansion in a class template's argument list may match a parameter that is not
// a pack ([temp.arg.general]/4, [temp.variadic]/5): `cpv<Vs...>` for `template <class F, class...
// Vs> struct cpv` is checked once `Vs` is substituted. In a deduction guide's result
// ([temp.deduct.guide], [over.match.class.deduct]), an alias template, a member alias, a function
// template's signature and body, and a requires-expression. libycxx `ycxx/core/ranges_zip.hpp`
// uses it in `cartesian_product_view`'s deduction guide and adaptor object.
template <class T> using all_t = T;
template <class A, class B> constexpr bool same = false;
template <class A> constexpr bool same<A, A> = true;

template <class F, class... Vs> struct cpv {
  cpv(F, Vs...) {}
  static constexpr int size = 1 + sizeof...(Vs);
};
template <class... Vs> cpv(Vs&&...) -> cpv<all_t<Vs>...>;

template <class A, class B, class C = char> struct three {};
template <class... Vs> using as_three = three<Vs...>;
static_assert(same<as_three<int, long>, three<int, long, char>>);
static_assert(same<as_three<int, long, short>, three<int, long, short>>);

template <class... Vs> struct holder {
  using type = cpv<Vs...>;
  using tail = cpv<int, Vs...>;
};
static_assert(same<holder<int, long>::type, cpv<int, long>>);
static_assert(same<holder<char>::tail, cpv<int, char>>);

template <class... Vs> int deduced(cpv<Vs...>*) { return sizeof...(Vs); }
template <class... Vs> auto make(Vs... vs) { return cpv<Vs...>(vs...); }
template <class... Vs>
  requires requires { cpv<all_t<Vs>...>(Vs()...); }
constexpr bool constructible(Vs...) { return true; }
constexpr bool constructible(...) { return false; }

int main() {
  cpv c(1, 2L);
  static_assert(same<decltype(c), cpv<int, long>>);
  cpv d(1);
  static_assert(same<decltype(d), cpv<int>>);
  if (decltype(c)::size != 2) return 1;
  if (deduced(static_cast<cpv<int, long, char>*>(nullptr)) != 3) return 2;
  auto m = make(1, 'c');
  static_assert(same<decltype(m), cpv<int, char>>);
  if (!constructible(1, 2) || constructible()) return 3;
  return 0;
}
