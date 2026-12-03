// XFAIL: gcc GCC 16 rejects a nested default member initializer used in an enclosing class's default argument or exception specification.
// XFAIL: clang Clang 23 rejects it as needed before the end of the enclosing class.
// Both are complete-class contexts of the enclosing class ([class.mem.general]/8), where the
// nested class's initializer sees the complete enclosing class. See docs/compatibility.toml.
struct Outer {
  struct Nested {
    int v = later;
  };
  constexpr int f(Nested n = Nested()) const { return n.v; }
  void g() noexcept(noexcept(Nested())) {}
  static constexpr int later = 6;
};

static_assert(Outer().f() == 6);
static_assert(noexcept(Outer().g()));
