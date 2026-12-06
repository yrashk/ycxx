// CHECKS: g-value n-np
#include "../coverage-checks.h"
// θ step 1 (#279), spec-only (split from p1-auto-namespace): `auto&` and `const auto*` at namespace scope
// ([dcl.spec.auto.general], [dcl.type.auto.deduct]).
template<class A, class B> struct same { static constexpr bool value = false; };
template<class A> struct same<A, A> { static constexpr bool value = true; };

auto g = 17;
auto& rg = g;
namespace n { const auto* np = &g; }
static_assert(same<decltype(n::np), const int*>::value);
static_assert(same<decltype(rg), int&>::value);

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  rg = 18;
  checks.check("g-value", bool(g == 18));
  checks.check("n-np", bool(*n::np == 18));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
