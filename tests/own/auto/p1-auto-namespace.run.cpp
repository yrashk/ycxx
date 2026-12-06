// CHECKS: g-value sg n-nl
#include "../coverage-checks.h"
// θ step 1 (#279), spec-only: `auto` variables at namespace scope, in a named namespace, and `static`
// ([dcl.spec.auto.general], [dcl.type.auto.deduct], [basic.start.static]).
template<class A, class B> struct same { static constexpr bool value = false; };
template<class A> struct same<A, A> { static constexpr bool value = true; };

auto g = 17;
static auto sg = 'g';
namespace n {
  auto nl = 100L;
}

static_assert(same<decltype(g), int>::value);
static_assert(same<decltype(sg), char>::value);
static_assert(same<decltype(n::nl), long>::value);

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  checks.fail_if("g-value", (g != 17) ? true : false);
  checks.fail_if("sg", (sg != 'g') ? true : false);
  checks.fail_if("n-nl", (n::nl != 100) ? true : false);
  g = 18;
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
