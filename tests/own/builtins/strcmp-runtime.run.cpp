// CHECKS: compare-0 compare compare-text compare-text-2 compare-2 compare-3 compare-4
#include "../coverage-checks.h"
// [cstring.syn]: strcmp compares the first differing characters as unsigned char.
#if !__has_builtin(__builtin_strcmp)
#error __builtin_strcmp is unavailable
#endif

int compare(const char* first, const char* second) {
  static_assert(__is_same(decltype(__builtin_strcmp(first, second)), int));
  return __builtin_strcmp(first, second);
}

using Coverage = ycxx_test::Checks<7>;

static int exercise(Coverage& checks, int argc, char**) {
  char text[] = "a19\0x";
  char equal[] = "a19\0y";
  const char digit = argc > 1 ? '2' : '1';
  text[1] = digit;
  equal[1] = digit;

  checks.fail_if("compare-0", (compare(text, equal) != 0) ? true : false);  // Different bytes after the first NUL.
  checks.fail_if("compare", (compare("a", text) >= 0) ? true : false);
  checks.fail_if("compare-text", (compare(text, "a") <= 0) ? true : false);
  checks.fail_if("compare-text-2", (compare(text, "a30") >= 0) ? true : false);  // The first difference decides.
  checks.fail_if("compare-2", (compare("a30", text) <= 0) ? true : false);
  checks.fail_if("compare-3", (compare("a\xff", "a\x01") <= 0) ? true : false);
  checks.fail_if("compare-4", (compare("a\x01", "a\xff") >= 0) ? true : false);
  return 0;
}

int main(int argc, char** argument_values) {
  Coverage checks;
  const int status = exercise(checks, argc, argument_values);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
