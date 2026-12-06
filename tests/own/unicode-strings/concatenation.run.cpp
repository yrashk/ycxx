// CHECKS: a-1 a-2 a-3 a-4 a-5 b-0 b-1 b-2 b-3
#include "../coverage-checks.h"
// [lex.string]: common encoding and the grouping of adjacent literal contents.
// EXIT: 0
static_assert(sizeof("a" u"\u00E9" u"😀" "z") == 6 * sizeof(char16_t));
static_assert(sizeof(U"\xA" "B" U"é") == 4 * sizeof(char32_t));
using Coverage = ycxx_test::Checks<9>;

static int exercise(Coverage& checks) {
  const char16_t* a = "a" u"\u00E9" u"😀" "z";
  const char32_t* b = U"\xA" "B" U"é";
  checks.check("a-1", bool(a[1] == 0xe9));
  checks.check("a-2", bool(a[2] == 0xd83d));
  checks.check("a-3", bool(a[3] == 0xde00));
  checks.check("a-4", bool(a[4] == 'z'));
  checks.check("a-5", bool(a[5] == 0));
  checks.check("b-0", bool(b[0] == 0x0a));
  checks.check("b-1", bool(b[1] == 'B'));
  checks.check("b-2", bool(b[2] == 0xe9));
  checks.check("b-3", bool(b[3] == 0));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
