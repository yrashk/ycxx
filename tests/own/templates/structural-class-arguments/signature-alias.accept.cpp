// [temp.alias]/2, [temp.deduct.call], [temp.over.link]: a function template's return and
// parameter types name an alias over a record-valued consteval call with dependent arguments.
// Each use substitutes the alias again and evaluates the call; a redeclaration is the same
// template. (Native names for such signatures are #317.)
template <long N, long D> struct Pair {
  static constexpr long num = N;
  static constexpr long den = D;
};

namespace detail {
struct Value {
  long num;
  long den;
  bool ok;
};
template <Value V> struct Result { using type = Pair<V.num, V.den>; };
template <class A, class B> consteval Value divide_of() { return {A::num * B::den, A::den * B::num, true}; }
}  // namespace detail

template <class A, class B> using divide = typename detail::Result<detail::divide_of<A, B>()>::type;

template <class Q> divide<Q, Pair<1, 2>> halve(Q);
template <class Q> divide<Q, Pair<1, 2>> halve(Q) { return {}; }

template <class Q, class P> constexpr long den_of(Q, P, divide<Q, P>* = nullptr) { return divide<Q, P>::den; }

static_assert(__is_same(decltype(halve(Pair<3, 1>{})), Pair<6, 1>));
static_assert(__is_same(decltype(halve(Pair<1, 3>{})), Pair<2, 3>));
static_assert(den_of(Pair<1, 2>{}, Pair<1, 4>{}) == 2);
