// CHECKS: suffix16-0 suffix16-2 suffix32-0 suffix32-2
#include "../coverage-checks.h"
// [lex.string], [expr.const]: constant reads and interior pointers to literal objects.
// EXIT: 0
static_assert(u"a\U0001F600z"[1] == 0xd83d);
static_assert(u"a\U0001F600z"[2] == 0xde00);
static_assert(u"a\U0001F600z"[4] == 0);
static_assert(U"a\U0001F600z"[1] == 0x1f600);
static_assert(U"a\U0001F600z"[3] == 0);
static constexpr const char16_t* suffix16 = &u"a\U0001F600z"[1];
static constexpr const char32_t* suffix32 = &U"a\U0001F600z"[1];
static_assert(suffix16[1] == 0xde00 && suffix32[1] == 'z');
using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  checks.check("suffix16-0", bool(suffix16[0] == 0xd83d));
  checks.check("suffix16-2", bool(suffix16[2] == 'z'));
  checks.check("suffix32-0", bool(suffix32[0] == 0x1f600));
  checks.check("suffix32-2", bool(suffix32[2] == 0));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
