// [temp.param]/11-12, [temp.arg.nontype]/4, [ratio.arithmetic]: a flat structural class declared
// in a namespace with an attribute (libycxx's visibility) is a parameter type. Reading its
// members as constants emits no symbol that names the value.
// EXIT: 0
namespace [[gnu::visibility("hidden")]] lib {
namespace detail {

template <class T> inline constexpr bool is_pair = false;

struct Value {
  long num;
  long den;
  bool ok;
};

}  // namespace detail

template <long N, long D> struct Pair {
  static constexpr long num = N;
  static constexpr long den = D;
};

namespace detail {

template <long N, long D> inline constexpr bool is_pair<Pair<N, D>> = true;

template <Value V> struct Result {
  static_assert(V.ok, "not representable");
  using type = Pair<V.ok ? V.num : 0, V.ok ? V.den : 1>;
};

template <class A, class B> consteval Value sum_of() {
  static_assert(is_pair<A> && is_pair<B>);
  return {A::num * B::den + B::num * A::den, A::den * B::den, true};
}

}  // namespace detail

template <class A, class B> using add = typename detail::Result<detail::sum_of<A, B>()>::type;

}  // namespace lib

namespace [[gnu::visibility("default")]] shared {
struct Key { int id; };
template <Key K> struct Tag { static constexpr int id = K.id; };
}  // namespace shared

using Sum = lib::add<lib::Pair<1, 2>, lib::Pair<1, 3>>;
static_assert(Sum::num == 5 && Sum::den == 6);
static_assert(__is_same(lib::detail::Result<lib::detail::Value{5, 6, true}>::type, Sum));
static_assert(shared::Tag<shared::Key{7}>::id == 7);

int main() { return Sum::num + shared::Tag<shared::Key{1}>::id == 6 ? 0 : 1; }
