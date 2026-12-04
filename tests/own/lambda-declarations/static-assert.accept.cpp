// [dcl.pre], [expr.prim.lambda]: evaluate lambdas in declaration-scope assertions.
static_assert([] { return true; }());
static_assert([] { return 2; }() < [] { return 3; }());

namespace checks {
constexpr int value = 11;
static_assert([n = value] { return n; }() == 11);

struct Record {
  static constexpr int value = 13;
  static_assert([] { return value; }() == 13);
};

template<int N> struct Template {
  static_assert([] { return N; }() > 0);
};
static_assert(sizeof(Template<1>) == 1);
}
