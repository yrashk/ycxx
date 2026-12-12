// A variable template of enumeration type as a dependent template argument for a non-type
// parameter of that type. An enumeration constant's value has the underlying type; the argument
// has the variable's enumeration type, which converts to the parameter's ([temp.arg.nontype]/1,
// [expr.const]/12). Reduced from <format>'s `formatter<R>` deriving from
// `__fmt_range_default<format_kind<R>, R, charT>` (#3714).
enum class K { off, seq };
enum U : unsigned char { none, some };
template <class T> concept HasValue = requires { typename T::value_type; };

template <class T> constexpr K kind = K::off;
template <HasValue T> constexpr K kind<T> = K::seq;
template <class T> constexpr U level = some;

template <K k, class T> struct D;
template <class T> struct D<K::seq, T> { int v = 7; };
template <class T> struct D<K::off, T> { int v = 1; };

// The base-specifier.
template <class T> struct F : D<kind<T>, T> {};
template <class T, class C> struct G;
template <HasValue T, class C> requires(kind<T> != K::off) struct G<T, C> : D<kind<T>, T> {};
// A member, an alias and a parenthesized argument.
template <class T> struct M { D<kind<T>, T> d; };
template <class T> using A = D<kind<T>, T>;
template <class T> struct P : D<(kind<T>), T> {};
// An unscoped enumeration with a fixed underlying type.
template <U u> struct E { static constexpr int v = u; };
template <class T> struct H : E<level<T>> {};

struct V { using value_type = int; };

int main() {
  F<V> f;
  F<int> g;
  G<V, char> h;
  M<V> m;
  A<int> a;
  P<V> p;
  static_assert(H<int>::v == 1);
  return f.v == 7 && g.v == 1 && h.v == 7 && m.d.v == 7 && a.v == 1 && p.v == 7 ? 0 : 1;
}
