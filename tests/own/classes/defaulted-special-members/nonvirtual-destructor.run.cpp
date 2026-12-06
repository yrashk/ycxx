// CHECKS: count-1 count-1-2 count-2 count-1-3 count-1-4 count-1-5 base-f
#include "../../coverage-checks.h"
// #157 [class.dtor]: a defaulted destructor that is not virtual, in a class with virtual functions,
// is defined once and destroys its subobjects, in ordinary classes and class templates.
// EXIT: 0
int ends = 0;
struct N {
  int v;
  N(int x = 1) noexcept : v(x) {}
  N(const N& o) noexcept : v(o.v) {}
  ~N() { ++ends; }
};

struct Ordinary { N n; ~Ordinary() = default; virtual int f() { return n.v; } };
struct Root { virtual int f() { return 1; } };
struct Derived : Root { N n; ~Derived() = default; };
struct Polymorphic { N n; virtual int f() { return n.v; } ~Polymorphic() = default; Polymorphic() noexcept = default; };
struct FromPolymorphic : Polymorphic { N m; ~FromPolymorphic() = default; int f() override { return m.v + 1; } };
template <class T> struct Templated : Root { T n; Templated() noexcept = default; Templated(const Templated&) noexcept = default; ~Templated() = default; };
template <class T> struct Base { T t; virtual int f() { return t.v; } Base() noexcept = default; };
template <class T> struct FromBase : Base<T> { FromBase() noexcept = default; FromBase(const FromBase&) noexcept = default; ~FromBase() = default; };
struct Holder { Templated<N> t; ~Holder() = default; };

template <class T> int count() noexcept {
  ends = 0;
  { T x; }
  return ends;
}

using Coverage = ycxx_test::Checks<7>;

static int exercise(Coverage& checks) {
  checks.fail_if("count-1", (count<Ordinary>() != 1) ? true : false);
  checks.fail_if("count-1-2", (count<Derived>() != 1) ? true : false);
  checks.fail_if("count-2", (count<FromPolymorphic>() != 2) ? true : false);
  checks.fail_if("count-1-3", (count<Templated<N>>() != 1) ? true : false);
  checks.fail_if("count-1-4", (count<FromBase<N>>() != 1) ? true : false);
  checks.fail_if("count-1-5", (count<Holder>() != 1) ? true : false);
  FromPolymorphic p;
  Polymorphic& base = p;
  const int final_status = base.f() == 2 ? 0 : 7;
  checks.check("base-f", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
