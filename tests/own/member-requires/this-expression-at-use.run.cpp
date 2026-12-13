// #2178: a class template member's requires-clause is not instantiated with its class
// ([temp.inst]/17). An expression in it that names a member through `this` depends on the
// class ([temp.dep.expr]/2), so it is analysed where the member is used, not while
// `struct D : VI<D>` instantiates its base with D still incomplete.
template <class T> T&& declval() noexcept;

template <class T> auto get(T& t) -> decltype(t.h()) { return t.h(); }
template <class T> auto deduced(T& t) { return t.h() * 2; }
struct fn {
  template <class T> static constexpr bool nothrow() { return noexcept(declval<T&>().h()); }
  template <class T> constexpr int operator()(T& t) const noexcept(nothrow<T>()) { return t.h() * 3; }
};
inline constexpr fn call{};

template <class D> struct VI {
  D& derived() { return static_cast<D&>(*this); }
  int g() requires requires { get(derived()); } { return get(derived()) + 1; }
  int d() requires requires { deduced(derived()); } { return deduced(derived()); }
  explicit operator bool() requires requires { call(derived()); } { return call(derived()) == 6; }
};

struct RV : VI<RV> { int h() { return 2; } };
struct NoH : VI<NoH> {};

template <class T> concept HasG = requires(T& t) { t.g(); };
static_assert(HasG<RV>);
static_assert(!HasG<NoH>);

int main() {
  RV r;
  if (r.g() != 3) return 1;
  if (r.d() != 4) return 2;
  return r ? 0 : 3;
}
