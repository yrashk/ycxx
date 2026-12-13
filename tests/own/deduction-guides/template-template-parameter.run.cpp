// #3718: a type template template parameter is a deducible template ([dcl.type.simple]/3): `P(args)`,
// `B{args}` and `P p(args);` deduce the class template it is bound to ([over.match.class.deduct]),
// and stay dependent until it is. `views::split(r, p)` and `ranges::to<vector>(r)` deduce
// `View(r, p)` and `C(r)` for a template template parameter.
template <class T> T&& declval() noexcept;
template <class A, class B> struct Pair { A a; B b; Pair(A x, B y) : a(x), b(y) {} };
template <class T> struct Box { T v; };
template <class T> Box(T) -> Box<T>;
template <class T, class U> struct Same { static constexpr bool value = false; };
template <class T> struct Same<T, T> { static constexpr bool value = true; };

template <template <class, class> class P>
struct make {
  template <class E, class F>
    requires requires { P(declval<E>(), declval<F>()); }
  constexpr auto operator()(E&& e, F&& f) const { return P(static_cast<E&&>(e), static_cast<F&&>(f)); }
};
template <template <class> class B, class T>
auto boxed(T t) { B b{t}; return b; }
template <template <class> class B, class T>
auto braced(T t) { return B{t}; }
template <template <class, class> class P, class... Ts>
auto many(Ts... ts) { P p(ts...); return p; }
template <template <class, class> class P> constexpr bool callable = requires { P(1, 2.0); };

int main() {
  auto p = make<Pair>{}(1, 'c');
  static_assert(Same<decltype(p), Pair<int, char>>::value);
  auto b = boxed<Box>(2L);
  static_assert(Same<decltype(b), Box<long>>::value);
  auto c = braced<Box>(3.0);
  static_assert(Same<decltype(c), Box<double>>::value);
  auto m = many<Pair>(4, 5u);
  static_assert(Same<decltype(m), Pair<int, unsigned>>::value);
  static_assert(callable<Pair>);
  return p.a + (p.b == 'c' ? 0 : 1) + int(b.v) + int(c.v) + m.a + int(m.b) == 15 ? 0 : 1;
}
