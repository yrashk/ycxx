// #3718: deduction for a type template template parameter happens once it is bound; a failure is
// reported for the instantiation ([dcl.type.simple]/3, [over.match.class.deduct]).
template <class A> struct One {
  One(A) {}
};
template <template <class> class B> auto two() { return B(1, 2); } //! error
template <template <class> class B> constexpr bool deducible = requires { B(1, 2); };
static_assert(!deducible<One>);
auto x = two<One>();
