// #1819: a pattern whose `decltype` operand names no pack is still no pack expansion
// ([temp.variadic]/5), and each element's type is checked once the packs are bound.
template <class... T> struct tup {};
template <unsigned long... I> struct seq {};
template <class A, class B> constexpr bool same = false;
template <class A> constexpr bool same<A, A> = true;
template <unsigned long... I> auto none(seq<I...>) { return tup<decltype(0)...>{}; } //! error
template <unsigned long... I> auto widths(seq<I...>) { return tup<decltype(I + 0)...>{}; }
static_assert(same<decltype(widths(seq<1, 2>{})), tup<int, int>>); //! error
int main() {}
