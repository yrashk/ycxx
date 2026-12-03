// #1762: a class template's constructor with a value-dependent noexcept-specifier. The condition
// is evaluated for each specialization when it is needed ([except.spec]/13, [temp.inst]/14), with
// the constructor's parameters in scope ([basic.scope.param]). Each check agrees with Clang.
// EXIT: 0
template<class T> struct Length { static constexpr int of(const T*) noexcept { return 1; } };
template<> struct Length<int> { static constexpr int of(const int*) { return 2; } };

// A unary noexcept naming a parameter, as `basic_string_view(const charT*)`'s.
template<class C> struct View {
  const C* p;
  int n;
  View(const C* s) noexcept(noexcept(Length<C>::of(s))) : p(s), n(Length<C>::of(s)) {}
  // A constructor template's own condition.
  template<class U> View(const C* s, U) noexcept(sizeof(U) > 1) : p(s), n(3) {}
  // Declared in the class, defined outside it.
  View(int, const C* s) noexcept(noexcept(Length<C>::of(s)));
};
template<class C> View<C>::View(int, const C* s) noexcept(noexcept(Length<C>::of(s))) : p(s), n(4) {}

// Through a defaulted template parameter, as `basic_string_view<charT, traits>`'s.
template<class C, class Traits = Length<C>> struct Traited {
  const C* p;
  constexpr Traited(const C* s) noexcept(noexcept(Traits::of(s))) : p(s) {}
};

// A built-in nothrow trait with dependent operands, as `fpos(streamoff)`'s.
template<class T> struct Holder {
  T v;
  constexpr Holder(int = 0) noexcept(__is_nothrow_constructible(T)) : v() {}
};

const char* text = "a";
const int* none = nullptr;
static_assert(noexcept(View<char>(text)));
static_assert(!noexcept(View<int>(none)));
static_assert(noexcept(View<char>(text, 1)));
static_assert(!noexcept(View<char>(text, 'c')));
static_assert(noexcept(View<char>(0, text)));
static_assert(!noexcept(View<int>(0, none)));
static_assert(noexcept(Traited<char>(text)));
static_assert(!noexcept(Traited<int>(none)));
static_assert(noexcept(Holder<int>()));
static_assert(noexcept(Holder<int*>(1)));

int main() {
  View<char> a(text);
  View<char> b(text, 1L);
  View<char> c(0, text);
  View<int> d(none);
  Traited<char> e(text);
  Holder<int> f;
  if (a.n != 1 || b.n != 3 || c.n != 4 || d.n != 2 || e.p != text || f.v != 0) return 1;
  return 0;
}
