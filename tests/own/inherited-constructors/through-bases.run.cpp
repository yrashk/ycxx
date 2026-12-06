// CHECKS: through-base hidden-by-base typedef-name-template-path
#include "../coverage-checks.h"
// #308: a base's own inherited constructors are among the constructors a using-declarator names
// ([namespace.udecl]/3, [class.inhctor.init]/1), unless that base hides them with one of its own
// (/11). `C(1)` runs `A(int)` through B's inheriting constructor; `C(2L)` runs B's `B(long)`,
// which hides `A(long)`.
struct A {
  int v;
  constexpr A(int t) : v(t) {}
  constexpr A(long t) : v(int(t) + 100) {}
};
struct B : A {
  using A::A;
  constexpr B(long t) : A(int(t) + 10) {}
  int b = 2;
};
struct C : B {
  using B::B;
  int c = 3;
};
// Through a typedef-name, with a constructor template at the end of the path.
struct T {
  int v;
  template <class U> constexpr T(U* p, U q) : v(int(*p) + int(q)) {}
};
struct U : T {
  using T::T;
};
struct W : U {
  using base = U;
  using base::base;
  int w = 4;
};

static_assert(C(1).v == 1 && C(1).b == 2 && C(1).c == 3);
static_assert(C(2L).v == 12);

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  C x(1);
  checks.fail_if("through-base", x.v != 1 || x.b != 2 || x.c != 3);
  C y(2L);
  checks.fail_if("hidden-by-base", y.v != 12);
  int k = 5;
  W z(&k, 6);
  checks.fail_if("typedef-name-template-path", z.v != 11 || z.w != 4);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
