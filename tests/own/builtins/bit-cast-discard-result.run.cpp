// CHECKS: discarded-comma discarded-choice
#include "../coverage-checks.h"
struct Result { unsigned value; };

constexpr unsigned discarded_comma(unsigned input) {
    (void)(++input, __builtin_bit_cast(Result, input));
    return input;
}

constexpr unsigned discarded_choice(unsigned input, bool left) {
    (void)(left ? __builtin_bit_cast(Result, ++input) : Result{input += 2});
    return input;
}

static_assert(discarded_comma(1) == 2);
static_assert(discarded_choice(1, true) == 2);
static_assert(discarded_choice(1, false) == 3);

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks, int argc, char**) {
    const auto input = static_cast<unsigned>(argc);
    checks.fail_if("discarded-comma", (discarded_comma(input) != input + 1) ? true : false);
    checks.fail_if("discarded-choice", (discarded_choice(input, (input & 1u) != 0) != input + ((input & 1u) != 0 ? 1 : 2)) ? true : false);
    return 0;
}

int main(int argc, char** argument_values) {
  Coverage checks;
  const int status = exercise(checks, argc, argument_values);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
