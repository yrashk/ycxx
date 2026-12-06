// CHECKS: g-value-10 cget g-value-11 get
#include "../coverage-checks.h"
// θ step 1 (#279), spec-only: `auto&` and `const auto&` return types deduce a reference to the returned
// lvalue; `auto*` deduces from a returned pointer ([dcl.spec.auto.general],
// [dcl.type.auto.deduct], [stmt.return]).
template<class A, class B> struct same { static constexpr bool value = false; };
template<class A> struct same<A, A> { static constexpr bool value = true; };

int g = 1;
auto& get() { return g; }
const auto& cget() { return g; }
auto* pget() { return &g; }

static_assert(same<decltype(get()), int&>::value);
static_assert(same<decltype(cget()), const int&>::value);
static_assert(same<decltype(pget()), int*>::value);

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  get() = 10;
  checks.fail_if("g-value-10", (g != 10) ? true : false);
  checks.fail_if("cget", (cget() != 10) ? true : false);
  *pget() = 11;
  checks.fail_if("g-value-11", (g != 11) ? true : false);
  checks.fail_if("get", (&get() != &g || &cget() != &g) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
