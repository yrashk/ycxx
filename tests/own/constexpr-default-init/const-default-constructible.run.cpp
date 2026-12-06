// #1825: a constexpr variable without an initializer is constant-initialized when its type is
// const-default-constructible ([dcl.constexpr], [expr.const.init], [dcl.init.general]/8): an
// empty class, one whose members all have default member initializers, or one with a
// user-provided default constructor (libycxx's `inline constexpr __ignore_type ignore;`).
// EXIT: 0
struct Ignore {
  constexpr const Ignore& operator=(int) const noexcept { return *this; }
  constexpr int k() const { return 5; }
};
inline constexpr Ignore ignore;
constexpr Ignore plain;
static_assert(plain.k() == 5);

struct Inner { int x = 3; };
struct Outer {
  Inner inner;
  int y = 4;
  constexpr int sum() const { return inner.x + y; }
};
constexpr Outer outer;
static_assert(outer.sum() == 7);

struct Defaulted {
  Defaulted() = default;
  Defaulted(int) {}
  constexpr int k() const { return 2; }
};
constexpr Defaulted defaulted;
static_assert(defaulted.k() == 2);

struct Constructed {
  int x;
  constexpr Constructed() : x(11) {}
};

int main() {
  ignore = 42;
  constexpr Ignore local;
  static_assert(local.k() == 5);
  constexpr Inner local_inner;
  static_assert(local_inner.x == 3);
  static constexpr Defaulted local_defaulted;
  constexpr Constructed local_constructed;
  static_assert(local_constructed.x == 11);
  return local.k() + local_inner.x + local_defaulted.k() + outer.sum() == 17 && local_constructed.x == 11 ? 0 : 1;
}
