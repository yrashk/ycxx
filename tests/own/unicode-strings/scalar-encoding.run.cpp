// CHECKS: a-0 a-1 a-2 a-3 a-4 b-0 b-1 b-2 b-3
#include "../coverage-checks.h"
// [lex.string]: UTF-16 and UTF-32 array types, code units, and terminators.
// EXIT: 0
using U16 = const char16_t (&)[5];
using U32 = const char32_t (&)[4];
static_assert(__is_same(decltype(u"aé😀"), U16));
static_assert(__is_same(decltype(U"aé😀"), U32));
static_assert(sizeof(u"") == sizeof(char16_t));
static_assert(sizeof(U"") == sizeof(char32_t));
using Coverage = ycxx_test::Checks<9>;

static int exercise(Coverage& checks) {
  const char16_t* a = u"aé😀";
  const char32_t* b = U"a\u00E9\U0001F600";
  checks.check("a-0", bool(a[0] == 0x61));
  checks.check("a-1", bool(a[1] == 0xe9));
  checks.check("a-2", bool(a[2] == 0xd83d));
  checks.check("a-3", bool(a[3] == 0xde00));
  checks.check("a-4", bool(a[4] == 0));
  checks.check("b-0", bool(b[0] == 0x61));
  checks.check("b-1", bool(b[1] == 0xe9));
  checks.check("b-2", bool(b[2] == 0x1f600));
  checks.check("b-3", bool(b[3] == 0));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
