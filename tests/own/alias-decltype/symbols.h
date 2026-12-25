// The declarations shared by symbols.run.cpp and symbols-peer.cpp: alias
// templates whose type is a dependent `decltype`, each named by a function template's signature.
// An alias template is transparent ([temp.alias]/2): the specialization's symbol writes the
// alias's `decltype` with the alias's arguments substituted, `DT <expression> E` (Itanium C++ ABI
// §5.1.5.3, §5.1.6). Each template has a distinct expression: Clang writes an expression
// equivalent to an earlier one as that one (LESSONS).
template <class T> T&& declval();
long g(int);
long g(int*);
template <class T> using conv_t = decltype(g(T()));
template <class T> conv_t<T> conv(const T& x) DEFINE({ return g(x); })

struct V {
  int a[3];
  int* begin() { return a; }
};
template <class R> using it_t = decltype(declval<R&>().begin());
template <class R> it_t<R> first(R& r) DEFINE({ return r.begin(); })

// The alias's second parameter, bound to a compound of the function template's.
template <class A, class B> using second_t = decltype(g(declval<B>()));
template <class T> second_t<double, T*> by_second(T* p) DEFINE({ return g(p); })

// A non-type argument: `getILi2EE`.
template <int N, class T> int get(T) { return N; }
template <class T, int N> using nth_t = decltype(get<N>(declval<T>()));
template <class T> nth_t<T, 2> second(T t) DEFINE({ return get<2>(t); })

// The alias as another template's argument, as `range_difference_t` is.
template <class T> struct tr { using type = long; };
template <class T> struct tr<T*> { using type = short; };
template <class R> using diff_t = typename tr<it_t<R>>::type;
template <class R> diff_t<R> diff(R&) DEFINE({ return 4; })

// A customization point object called: its variable's name, `L_Z <encoding> E`.
namespace ns { inline namespace v1 {
struct begin_fn {
  template <class T> constexpr auto operator()(T& t) const { return t.begin(); }
};
inline namespace cpo { inline constexpr begin_fn begin{}; }
template <class R> using iterator_t = decltype(ns::begin(declval<R&>()));
template <class R> iterator_t<R> cpo_first(R& r) DEFINE({ return r.begin(); })
// The same in a trailing return type (#1884), which wrote `sr 2ns E 5begin` before.
template <class R> auto cpo_trailing(R& r) -> decltype(ns::begin(r)) DEFINE({ return r.begin() + 1; })
}}  // namespace ns::v1

// A pack expansion in the alias: `sp`.
inline long sum(int a, long b) { return a + b; }
template <class... A> using sum_t = decltype(sum(declval<A>()...));
template <class... A> sum_t<A...> add(A... a) DEFINE({ return sum(a...); })

template <class T> using ptr_t = decltype(&declval<T&>());
template <class T> const ptr_t<T>* addr(const T*) DEFINE({ return nullptr; })
