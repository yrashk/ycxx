// CHECKS: raw-0 raw-1 raw-2 raw-3 raw-4 raw-5 high-0 high-1 high-2 high-3 units-0 units-1
// CHECKS: units-2 units-3 units-4
#include "../coverage-checks.h"
// [lex.string]: raw characters and numeric escapes that each contribute one code unit.
// EXIT: 0
using Coverage = ycxx_test::Checks<15>;

static int exercise(Coverage& checks) {
  const char16_t* raw = uR"==(é😀\n)==";
  const char32_t* high = U"\xFFFFFFFF\0\U0010FFFF";
  const char16_t* units = u"\xD800\xFFFF\0z";
  checks.check("raw-0", bool(raw[0] == 0xe9));
  checks.check("raw-1", bool(raw[1] == 0xd83d));
  checks.check("raw-2", bool(raw[2] == 0xde00));
  checks.check("raw-3", bool(raw[3] == '\\'));
  checks.check("raw-4", bool(raw[4] == 'n'));
  checks.check("raw-5", bool(raw[5] == 0));
  checks.check("high-0", bool(high[0] == 0xffffffffu));
  checks.check("high-1", bool(high[1] == 0));
  checks.check("high-2", bool(high[2] == 0x10ffff));
  checks.check("high-3", bool(high[3] == 0));
  checks.check("units-0", bool(units[0] == 0xd800));
  checks.check("units-1", bool(units[1] == 0xffff));
  checks.check("units-2", bool(units[2] == 0));
  checks.check("units-3", bool(units[3] == 'z'));
  checks.check("units-4", bool(units[4] == 0));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
