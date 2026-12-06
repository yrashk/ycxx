// CHECKS: enabled-true disabled enabled-disabled
#include "../coverage-checks.h"
// Inherited static names designate the base specialization's original objects (#308).
// EXIT: 0
template<bool B> struct Constant { static constexpr bool value = B; };
template<bool B> using Bool = Constant<B>;
template<class T, class U> struct IsSame : Bool<__is_same(T, U)> {};

using Enabled = IsSame<int, int>;
using Disabled = IsSame<int, long>;
const bool& enabled = Enabled::value;
const bool* disabled = &Disabled::value;

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  checks.check("enabled-true", bool(&enabled == &Bool<true>::value));
  checks.check("disabled", bool(disabled == &Bool<false>::value));
  checks.check("enabled-disabled", bool(&enabled != disabled));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
