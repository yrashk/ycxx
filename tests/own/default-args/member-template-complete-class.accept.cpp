// #1607: [class.mem.general], [except.spec], [dcl.fct.default], [temp.mem]:
// Complete-class context for ordinary classes' member template default arguments
// and member function exception specifications, including range-access CPO
// `noexcept(nothrow<T>())` calling a static consteval member template.

struct O {
  template <class U>
  constexpr int f(U, int k = K) const {
    return k;
  }
  template <class U>
  constexpr int f_enum(U, int k = E) const {
    return k;
  }
  template <class U>
  constexpr int f_size(U, int k = sizeof(Nested) + sizeof(field)) const {
    return k;
  }
  template <class U>
  int unused_dep(U, int k = U::missing) const {
    return k;
  }
  struct Nested {
    char c[4];
  };
  int field = 0;
  enum { E = 7 };
  static constexpr int K = 3;
};
static_assert(O{}.f(1) == 3);
static_assert(O{}.f_enum(1) == 7);
static_assert(O{}.f_size(1) == 4 + sizeof(int));

// Ordinary member exception specification calling an earlier member with a default argument.
struct S {
  static constexpr int g(int, int y = 2) noexcept { return y; }
  static void h() noexcept(noexcept(g(1))) {}
  template <class T>
  static constexpr int gt(T, int y = K) noexcept {
    return y;
  }
  static void ht() noexcept(noexcept(gt(1))) {}
  static constexpr int K = 5;
};
static_assert(noexcept(S::h()));
static_assert(noexcept(S::ht()));

// libycxx range-access CPO shape: non-static member template noexcept calling a static consteval/constexpr member template.
struct fn {
  template <class T>
  static consteval bool nothrow() {
    return true;
  }
  template <class T>
  constexpr int operator()(T&&) const noexcept(nothrow<T>()) {
    return 1;
  }
};
inline constexpr fn call{};
static_assert(call(1) == 1);
static_assert(noexcept(call(1)));

struct fn_constexpr {
  template <class T>
  static constexpr bool nothrow() {
    return sizeof(T) > 0;
  }
  template <class T>
  constexpr int operator()(T&&) const noexcept(nothrow<T>()) {
    return 2;
  }
};
inline constexpr fn_constexpr call2{};
static_assert(call2(1) == 2);
static_assert(noexcept(call2(1)));
