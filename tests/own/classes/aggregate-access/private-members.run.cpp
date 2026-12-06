// CHECKS: a-get z-get p-get u-a r-get h-get x-get s-i
#include "../../coverage-checks.h"
// [dcl.init.aggr]/1: a class with a private or protected direct non-static data member, or a
// private or protected direct base, is not an aggregate. Without a user-declared constructor,
// `{}` value-initializes it and `{x}` copies it ([dcl.init.list]/3.5, /3.7) (#2531).
class N {
  int v = 7;
public:
  constexpr int get() const { return v; }
};
class Z {
  int v;
public:
  int get() const { return v; }
};
struct P {
protected:
  int v;
public:
  int get() const { return v; }
};
// Private static data members and member functions leave an aggregate.
struct Pub {
  int a;
private:
  static int s;
  int f() const { return a; }
};
struct Base { int x; };
struct Private : private Base { int get() const { return x; } };
struct Protected : protected Base {};
// A public base that is not an aggregate is an element of one.
struct Holder : N { int y; };
// An anonymous union's members are the class's.
class Hidden {
  union { int i; float f; };
public:
  int get() const { return i; }
};
struct Shown { union { int i; float f; }; };

static_assert(!__is_aggregate(N) && !__is_aggregate(Z) && !__is_aggregate(P));
static_assert(__is_aggregate(Pub) && __is_aggregate(Base) && __is_aggregate(Holder));
static_assert(!__is_aggregate(Private) && !__is_aggregate(Protected));
static_assert(!__is_aggregate(Hidden) && __is_aggregate(Shown));

constexpr N k{};
static_assert(k.get() == 7);
constexpr int copied() {
  N a{};
  N b{a};
  return b.get();
}
static_assert(copied() == 7);

using Coverage = ycxx_test::Checks<8>;

static int exercise(Coverage& checks) {
  N a{};
  N b;
  N c = N();
  N d{a};
  N e = {b};
  N f{N{}};
  checks.fail_if("a-get", (a.get() + b.get() + c.get() + d.get() + e.get() + f.get() != 42) ? true : false);
  Z z{};
  checks.fail_if("z-get", (z.get() != 0) ? true : false);
  P p{};
  checks.fail_if("p-get", (p.get() != 0) ? true : false);
  Pub u{4};
  checks.fail_if("u-a", (u.a != 4) ? true : false);
  Private r{};
  checks.fail_if("r-get", (r.get() != 0) ? true : false);
  Holder h{{}, 2};
  Holder g{N{}, 3};
  checks.fail_if("h-get", (h.get() + h.y + g.get() + g.y != 19) ? true : false);
  Hidden x{};
  checks.fail_if("x-get", (x.get() != 0) ? true : false);
  Shown s{5};
  checks.fail_if("s-i", (s.i != 5) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
