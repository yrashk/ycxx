// #2100, #297: a member alias of a class template whose pack-index-specifier's index depends on
// another template parameter ([dcl.type.pack.index], [temp.variadic]). Each specialization reads
// the alias again with its arguments bound. The index of `<functional>`'s `bind` argument type
// (`_Up...[is_placeholder_v<remove_cvref_t<_CvTD>> - 1]&&`) has this shape. ycxx crashed on the
// `sizeof(T) - 1` index and rejected the variable template ones.
template <class T> inline constexpr int pos_v = 1;
template <> inline constexpr int pos_v<long> = 2;
template <class T> struct rm { using type = T; };
template <class T> struct rm<const T> { using type = T; };
template <class T> using rm_t = typename rm<T>::type;

template <class T, class... U> struct BySize { using type = U...[sizeof(T) - 1]&&; };
static_assert(__is_same(BySize<char, int, long>::type, int&&));
static_assert(__is_same(BySize<short, int, long>::type, long&&));

template <class T, class... U> struct ByVariable { using type = U...[pos_v<rm_t<T>> - 1]; };
static_assert(__is_same(ByVariable<const char, int, long>::type, int));
static_assert(__is_same(ByVariable<const long, int, long>::type, long));

// A constrained partial specialization, as `bind`'s.
template <class T, class... U> struct Arg { using type = void; };
template <class T, class... U>
  requires(pos_v<rm_t<T>> > 0) && (pos_v<rm_t<T>> <= static_cast<int>(sizeof...(U)))
struct Arg<T, U...> {
  using type = U...[pos_v<rm_t<T>> - 1]&&;
};
static_assert(__is_same(Arg<char, int, long>::type, int&&));
static_assert(__is_same(Arg<const long, int, long>::type, long&&));
static_assert(__is_same(Arg<long, int>::type, void));

int main() {
  int i = 7;
  long l = 9;
  Arg<char, int, long>::type a = static_cast<int&&>(i);
  Arg<long, int, long>::type b = static_cast<long&&>(l);
  return a + b == 16 ? 0 : 1;
}
