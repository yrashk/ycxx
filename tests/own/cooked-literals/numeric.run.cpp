// CHECKS: floating-cooked hex-floating-cooked raw-integer-spelling raw-large-integer raw-floating-spelling
#include "../coverage-checks.h"

// [lex.ext]: a cooked long double operator takes precedence over the raw form.
constexpr long double operator""_cooked(long double value) { return value; }
constexpr long double operator""_cooked(const char*) { return -1.0L; }
constexpr const char* operator""_written(const char* value) { return value; }

constexpr bool equal(const char* actual, const char* expected) {
  while (*actual && *actual == *expected) {
    ++actual;
    ++expected;
  }
  return *actual == *expected;
}

static_assert(1.0000000000000000001_cooked == 1.0000000000000000001L);

int main() {
  ycxx_test::Checks<5> checks;
  checks.check("floating-cooked", 1.25_cooked == 1.25L);
  checks.check("hex-floating-cooked", 0x1.8p1_cooked == 3.0L);
  checks.check("raw-integer-spelling", equal(0b10'10_written, "0b10'10"));
  checks.check("raw-large-integer", equal(184467440737095516160_written, "184467440737095516160"));
  checks.check("raw-floating-spelling", equal(1.25e+2_written, "1.25e+2"));
  checks.report();
  return checks.passed() ? 0 : 1;
}
