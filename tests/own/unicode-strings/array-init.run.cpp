// CHECKS: a-0 a-1 a-2 a-3 a-5 letters-2 letters-5 b-0 b-1 b-2
#include "../coverage-checks.h"
// [dcl.init.string]: direct and braced character array initialization and zero padding.
// EXIT: 0
static constexpr char16_t text[] = u"é😀";
static constexpr char32_t letters[6]{U"xé"};
static_assert(sizeof(text) / sizeof(char16_t) == 4);
using Coverage = ycxx_test::Checks<10>;

static int exercise(Coverage& checks) {
  char16_t a[6] = u"é😀";
  char32_t b[] = {U"xé"};
  a[0] = text[1];
  checks.check("a-0", bool(a[0] == 0xd83d));
  checks.check("a-1", bool(a[1] == 0xd83d));
  checks.check("a-2", bool(a[2] == 0xde00));
  checks.check("a-3", bool(a[3] == 0));
  checks.check("a-5", bool(a[5] == 0));
  checks.check("letters-2", bool(letters[2] == 0));
  checks.check("letters-5", bool(letters[5] == 0));
  checks.check("b-0", bool(b[0] == 'x'));
  checks.check("b-1", bool(b[1] == 0xe9));
  checks.check("b-2", bool(b[2] == 0));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
