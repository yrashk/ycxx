// CHECKS: first-value second-value
#include "../coverage-checks.h"
// [class.ctor.general], [dcl.constexpr]: runtime construction with a constexpr specifier.
struct Inline {
  int value;

  constexpr Inline(int input) noexcept : value(input + 2) {
    value += 3;
  }
};

struct Separate {
  int value;
  constexpr Separate(int input);
};

constexpr Separate::Separate(int input) : value(input * 3) {}

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks, int argc, char**) {
  const int input = argc % 7;
  Inline first(input);
  Separate second(input);
  checks.check("first-value", bool(first.value == input + 5));
  checks.check("second-value", bool(second.value == input * 3));
  return 0;
}

int main(int argc, char** argument_values) {
  Coverage checks;
  const int status = exercise(checks, argc, argument_values);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
