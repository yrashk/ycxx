// #3718: a deduction-guide's requires-clause and explicit-specifier name the guide's own template
// parameters when they are checked ([temp.deduct.guide], [over.match.class.deduct]/1,
// [temp.constr.atomic], [dcl.fct.spec]); `std::views::iota(0, 5)` checks `iota_view(w, b)`, whose
// guide is constrained, in a requires-expression.
template <class T, class U> struct same { static constexpr bool value = false; };
template <class T> struct same<T, T> { static constexpr bool value = true; };
template <class T> struct identity { using type = T; };
template <class T> T&& declval() noexcept;

// The constructors deduce nothing: only the guides do.
template <class W, class B> struct View {
  int k;
  explicit View(typename identity<W>::type, typename identity<B>::type) : k(int(sizeof(W) + sizeof(B))) {}
};
template <class W, class B>
  requires(sizeof(W) == sizeof(B))
View(W, B) -> View<W, B>;
template <class W, class B>
  requires(sizeof(W) != sizeof(B) && __is_same(B, char))
View(W, B) -> View<W, long>;

template <class T> struct Box {
  int k;
  Box(typename identity<T>::type) : k(int(sizeof(T))) {}
};
template <class T> explicit(sizeof(T) == 1) Box(T) -> Box<T>;

// The library's shape: a member function template whose requires-clause deduces the class.
struct make_view {
  template <class W, class B>
    requires requires { View(declval<W>(), declval<B>()); }
  auto operator()(W&& w, B&& b) const { return View(static_cast<W&&>(w), static_cast<B&&>(b)); }
};
template <class W, class B>
constexpr bool viewable = requires { View(declval<W>(), declval<B>()); };

static_assert(viewable<int, int>);
static_assert(viewable<int, char>);
static_assert(!viewable<int, short>);

int main() {
  View a(1, 2);
  static_assert(same<decltype(a), View<int, int>>::value);
  View b(1, 'c');
  static_assert(same<decltype(b), View<int, long>>::value);
  Box c(1);
  Box d('c');
  Box e = 2.0;
  auto f = make_view{}(0, 5);
  static_assert(same<decltype(f), View<int, int>>::value);
  return a.k == 8 && b.k == 12 && c.k == 4 && d.k == 1 && e.k == 8 && f.k == 8 ? 0 : 1;
}
