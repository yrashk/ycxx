// [expr.sizeof], [temp.alias], [temp.variadic], #3002.
template <class T, T... I> struct Sequence {};
#if __has_builtin(__make_integer_seq)
template <unsigned N> using Make = __make_integer_seq<Sequence, unsigned, N>;
#else
template <unsigned N> using Make = Sequence<unsigned, __integer_pack(N)...>;
#endif
template <class... T> using Indices = Make<sizeof...(T)>;
template <class I, class... T> struct Product {};
template <class... T> using Indexed = Product<Indices<T...>, T...>;
template <class... T> using Prefixed = Product<Indices<char, T...>, char, T...>;
template <unsigned N> struct Size {};
template <class... T> using Extent = Size<sizeof...(T)>;

static_assert(__is_same(Indices<>, Sequence<unsigned>));
static_assert(__is_same(Indexed<>, Product<Sequence<unsigned>>));
static_assert(__is_same(Indexed<int>, Product<Sequence<unsigned, 0>, int>));
static_assert(__is_same(Indexed<int, char>, Product<Sequence<unsigned, 0, 1>, int, char>));
static_assert(__is_same(Prefixed<>, Product<Sequence<unsigned, 0>, char>));
static_assert(__is_same(Prefixed<int, short>, Product<Sequence<unsigned, 0, 1, 2>, char, int, short>));
static_assert(__is_same(Extent<>, Size<0>));
static_assert(__is_same(Extent<int, short>, Size<2>));

template <class... T> int sized(Extent<T...>) { return sizeof...(T); }
template int sized<int, short>(Size<2>);
