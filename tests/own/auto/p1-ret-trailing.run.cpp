// CHECKS: f-result g-result x-value decl-only
#include "../coverage-checks.h"
// θ step 1 (#279), spec-only: `auto` with a trailing return type is not deduced; the trailing type is the
// return type and the return operand converts to it ([dcl.spec.auto.general], [dcl.fct]).
template<class A, class B> struct same { static constexpr bool value = false; };
template<class A> struct same<A, A> { static constexpr bool value = true; };

auto f() -> int { return 'a'; }
auto g(long v) -> long { return v * 2; }
int x = 3;
auto h() -> int& { return x; }
auto decl_only() -> char;

static_assert(same<decltype(f()), int>::value);
static_assert(same<decltype(g(1)), long>::value);
static_assert(same<decltype(h()), int&>::value);
static_assert(same<decltype(decl_only()), char>::value);

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  checks.fail_if("f-result", (f() != 97) ? true : false);
  checks.fail_if("g-result", (g(21) != 42) ? true : false);
  h() = 4;
  checks.fail_if("x-value", (x != 4) ? true : false);
  checks.fail_if("decl-only", (decl_only() != 'd') ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}

auto decl_only() -> char { return 'd'; }
