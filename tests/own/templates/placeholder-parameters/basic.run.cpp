// CHECKS: c-get get sizeof-cw big
#include "../../coverage-checks.h"
// #1244: a non-type template parameter declared `auto` takes each argument's type
// ([temp.param]/7, [temp.arg.nontype]/1, [dcl.type.auto.deduct]); inside the template its value
// and `decltype(X)` are those of the argument.
// EXIT: 0
template<auto X> struct cw {
  static constexpr auto value = X;
  using type = decltype(X);
  type get() const { return X; }
};
template<auto N> int get() { return N; }
template<auto N> constexpr auto twice() { return N * 2; }
enum class Color { red, green };
using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  cw<3> c;
  checks.fail_if("c-get", (c.get() != 3 || cw<'a'>::value != 'a') ? true : false);
  checks.fail_if("get", (get<3>() + get<'a'>() != 100) ? true : false);
  checks.fail_if("sizeof-cw", (sizeof(cw<'a'>::type) != 1 || sizeof(cw<3L>::type) != sizeof(long)) ? true : false);
  static_assert(twice<21>() == 42);
  static_assert(cw<Color::green>::value == Color::green);
  static_assert(cw<true>::value);
  unsigned long long big = cw<~0ULL>::value;
  const int final_status = big == ~0ULL ? 0 : 4;
  checks.check("big", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
