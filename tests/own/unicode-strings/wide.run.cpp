// CHECKS: length a-0 sizeof-b pick
#include "../coverage-checks.h"
// [lex.string], [dcl.init.string]: wide string literals are arrays of const wchar_t, encoded
// in UTF-32 with a 4-byte wchar_t on the supported targets (#1117, #1245).
// EXIT: 0
static_assert(sizeof(L"ab") == 3 * sizeof(wchar_t));
static_assert(sizeof(L"\U0001F600") == 2 * sizeof(wchar_t));
static_assert(L"\U0001F600"[0] == 0x1F600);
static_assert(sizeof(L"a" "b" L"é") == 4 * sizeof(wchar_t));
static_assert(sizeof(LR"(a\b)") == 4 * sizeof(wchar_t));
constexpr const wchar_t* all_ones = L"\xFFFFFFFF";
static_assert(all_ones[0] == -1);  // wchar_t is signed
constexpr wchar_t table[] = L"true";
static_assert(sizeof(table) / sizeof(wchar_t) == 5 && table[3] == L'e' && table[4] == 0);
consteval int encoding() {
  constexpr wchar_t s[] = L"\U0001F600";
  return sizeof(s) / sizeof(wchar_t) == 2 && static_cast<unsigned long>(s[0]) == 0x1F600 ? 32 : 0;
}
static_assert(encoding() == 32);
template <class C> constexpr const C* pick(const char* n, const wchar_t* w) {
  if constexpr (__is_same(C, char)) return n;
  else return w;
}
int length(const wchar_t* p) {
  int n = 0;
  while (p[n]) ++n;
  return n;
}
using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  const wchar_t* p = L"x😀z";
  wchar_t a[6] = L"hé";
  wchar_t b[] = {L"q"};
  checks.fail_if("length", (length(p) != 3 || p[1] != 0x1F600 || p[2] != L'z') ? true : false);
  checks.fail_if("a-0", (a[0] != L'h' || a[1] != 0xe9 || a[2] != 0 || a[5] != 0) ? true : false);
  checks.fail_if("sizeof-b", (sizeof(b) != 2 * sizeof(wchar_t) || b[0] != L'q') ? true : false);
  checks.fail_if("pick", (pick<wchar_t>("false", L"false")[4] != L'e') ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
