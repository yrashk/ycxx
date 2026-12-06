// CHECKS: s-1 c-value
#include "../coverage-checks.h"
// [lex.string], [lex.ccon]: the reported UTF-16 pointer and UTF-32 character case (#288).
// EXIT: 0
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) { const char16_t* s = u"ab"; char32_t c = U'x'; checks.check("s-1", bool(s[1] == u'b'));
  checks.check("c-value", bool(c == 120));
  return 0; }

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
