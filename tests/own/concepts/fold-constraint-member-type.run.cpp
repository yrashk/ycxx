// #2657: a fold-expanded constraint whose concept-id maps a parameter to a member type of a pack
// element (`same<typename decay<Args>::type, Args> && ...`) is checked element by element, with
// the member looked up where the constraint is checked ([temp.constr.fold], [temp.constr.normal],
// [temp.constr.atomic]). libycxx `ycxx/core/ranges_adaptor.hpp` constrains `__bind_adaptor` so,
// which `views::transform(f)` calls.
template <class T> struct decay { using type = T; };
template <class T> struct decay<T&> { using type = T; };
template <class T> struct decay<const T> { using type = T; };
template <class T> using decay_t = typename decay<T>::type;
template <class T, class U> concept same = __is_same(T, U);
template <class T> concept small = sizeof(T) <= 4;
template <class T, class U> concept constructible = __is_constructible(T, U);

template <class... Args> requires(same<typename decay<Args>::type, Args> && ...)
constexpr int plain(Args...) { return sizeof...(Args); }
template <class A, class... Args> requires(constructible<decay_t<Args>, Args> && ...)
constexpr int bind(const A&, Args&&...) { return sizeof...(Args); }
template <class... Args> requires(small<decay_t<Args>> || ...)
constexpr int any_small(Args&&...) { return 1; }
template <class... Args> constexpr int any_small(Args&&...) { return 0; }
template <class... Args> requires(same<int, typename decay<Args>::type> && ... && true)
constexpr int binary(Args...) { return 1; }

struct big { char bytes[16]; };
struct fn { int operator()(int x) const { return x; } };

static_assert(plain(1, 2L, 'c') == 3);
static_assert(plain() == 0);
static_assert(bind(fn{}, fn{}) == 1);
static_assert(bind(0, 1, fn{}, 2.0) == 3);
static_assert(any_small(big{}, 1) == 1);
static_assert(any_small(big{}, big{}) == 0);
static_assert(binary(1, 2) == 1);

template <class... Args> concept all_ints = (same<typename decay<Args>::type, int> && ...);
static_assert(all_ints<int, int&, const int>);
static_assert(!all_ints<int, long>);

int main() {
  const int c = 1;
  int r = bind(fn{}, c) == 1 ? 0 : 1;
  r += plain(c, 2) == 2 ? 0 : 1;
  return r;
}
