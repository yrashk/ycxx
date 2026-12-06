// CHECKS: add add-shades
#include "../coverage-checks.h"
// Generic lambda specializations see block-scope enumerators at their definition. [enum.udecl] (#1744)
// EXIT: 0
namespace palette {
enum class Shade { red = 7, amber = 4 };
enum class Alternate { red = 20 };
}

constexpr int add_shades(int delta) {
  using palette::Shade;
  using enum Shade;
  auto outer = [](auto value) { return static_cast<int>(red) + static_cast<int>(value); };
  {
    using palette::Alternate;
    using enum Alternate;
    auto inner = [](auto value) {
      return static_cast<int>(red) + static_cast<int>(amber) + static_cast<int>(value);
    };
    return outer(delta) + inner(delta);
  }
}

auto make_adder() {
  using palette::Shade;
  using enum Shade;
  return [](auto value) { return static_cast<int>(red) + static_cast<int>(value); };
}

static_assert(add_shades(1) == 33);
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  auto add = make_adder();
  checks.fail_if("add", bool(add(2) != 9));
  checks.fail_if("add-shades", bool(add_shades(3) != 37));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
