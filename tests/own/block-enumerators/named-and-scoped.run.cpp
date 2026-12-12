// CHECKS: unscoped-value scoped-value underlying-type shadowed-name declarator-value template-argument
#include "../coverage-checks.h"
// A named or scoped enumeration in a block: its name is a block-scope tag, an unscoped
// enumeration's enumerators are in the block and a scoped one's in its own scope.
// [dcl.enum], [basic.scope.block], [basic.scope.enum], [class.local]
// EXIT: 0
enum Color { outer_red = 100 };

template <class E> constexpr auto as_underlying(E e) { return static_cast<__underlying_type(E)>(e); }

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  enum Color { red, green = 5 };
  enum class Mode : unsigned char { off, on };
  enum struct Level : short { low = -2, high = 7 };
  Color c = green;
  Mode m = Mode::on;
  static_assert(__is_same(__underlying_type(Mode), unsigned char));
  static_assert(__is_same(__underlying_type(Level), short));
  static_assert(!__is_same(Color, ::Color));
  checks.fail_if("unscoped-value", bool(c != 5 || red != 0));
  checks.fail_if("scoped-value", bool(m == Mode::off || static_cast<int>(Level::low) != -2));
  checks.fail_if("underlying-type", bool(sizeof(Mode) != 1 || sizeof(Level) != sizeof(short)));
  int shadowed = 0;
  {
    enum class Mode { off = 3, on };
    shadowed = static_cast<int>(Mode::on);
  }
  checks.fail_if("shadowed-name", bool(shadowed != 4 || static_cast<int>(Mode::on) != 1));
  enum Step { first = 2, second } s = second;
  checks.fail_if("declarator-value", bool(s != 3));
  checks.fail_if("template-argument", bool(as_underlying(Level::high) != 7 || as_underlying(Mode::on) != 1));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
