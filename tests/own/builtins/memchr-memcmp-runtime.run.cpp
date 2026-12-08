// CHECKS: find-s find-s-2 find-null-nullptr find-null-nullptr-2 find-s-3 find-s-4 find-s-5
// CHECKS: find-s-6 find-s-7 static-cast-found text-1 compare-0 compare-s compare compare-0-2
// CHECKS: compare-0-3 compare-2 compare-3 compare-s-2 memchr-s memcmp find-in memchr-abc
#include "../coverage-checks.h"
// __builtin_memchr and __builtin_memcmp behave as the C library's memchr and memcmp
// (docs/EXTENSIONS.md): bytes compare as unsigned char, the searched value is converted to
// unsigned char, and a zero length finds nothing and compares equal.
using Size = decltype(sizeof(0));

// As libycxx's run-time wrappers take them (`include/ycxx/core/mem_builtins.hpp`).
const void* find(const void* s, int c, Size n) noexcept { return __builtin_memchr(s, c, n); }
int compare(const void* a, const void* b, Size n) noexcept { return __builtin_memcmp(a, b, n); }

template <class T>
const T* find_in(const T* s, int c, Size n) {
  return static_cast<const T*>(__builtin_memchr(s, c, n * sizeof(T)));
}

using Coverage = ycxx_test::Checks<23>;

static int exercise(Coverage& checks, int argc, char**) {
  // `argc` keeps the lengths and values out of constant folding.
  const Size one = argc;
  char text[] = "abcabc\0x\xff";
  const char* const s = text;
  checks.fail_if("find-s", (find(s, 'c', 3 * one) != s + 2) ? true : false);
  checks.fail_if("find-s-2", (find(s + 3, 'c', 3 * one) != s + 5) ? true : false);
  checks.fail_if("find-null-nullptr", (find(s, 'z', 6 * one) != nullptr) ? true : false);
  checks.fail_if("find-null-nullptr-2", (find(s, 'a', 0 * one) != nullptr) ? true : false);
  checks.fail_if("find-s-3", (find(s, '\0', 10 * one) != s + 6) ? true : false);  // a NUL does not end the search
  checks.fail_if("find-s-4", (find(s, 'x', 10 * one) != s + 7) ? true : false);
  checks.fail_if("find-s-5", (find(s, 0xff, 10 * one) != s + 8) ? true : false);   // converted to unsigned char
  checks.fail_if("find-s-6", (find(s, -1, 10 * one) != s + 8) ? true : false);
  checks.fail_if("find-s-7", (find(s, 'b' + 256, 10 * one) != s + 1) ? true : false);

  void* found = __builtin_memchr(text, 'b', 3 * one);  // the C signature: `void*`
  checks.fail_if("static-cast-found", (static_cast<char*>(found) != text + 1) ? true : false);
  *static_cast<char*>(found) = 'B';
  checks.fail_if("text-1", (text[1] != 'B') ? true : false);
  text[1] = 'b';

  checks.fail_if("compare-0", (compare(s, "abc", 3 * one) != 0) ? true : false);
  checks.fail_if("compare-s", (compare(s, "abd", 3 * one) >= 0) ? true : false);
  checks.fail_if("compare", (compare("abd", s, 3 * one) <= 0) ? true : false);
  checks.fail_if("compare-0-2", (compare(s, "zzz", 0 * one) != 0) ? true : false);
  checks.fail_if("compare-0-3", (compare(s + 7, "x", 1 * one) != 0) ? true : false);
  checks.fail_if("compare-2", (compare(s + 8, "a", 1 * one) <= 0) ? true : false);  // 0xff > 'a' as unsigned char
  checks.fail_if("compare-3", (compare("a", s + 8, 1 * one) >= 0) ? true : false);
  checks.fail_if("compare-s-2", (compare(s, "abcabc\0y", 8 * one) >= 0) ? true : false);  // past a NUL

  // Each argument is evaluated once.
  Size calls = 0;
  const char* p = s;
  checks.fail_if("memchr-s", (__builtin_memchr(p++, (++calls, 'a'), (calls += 10, 1 * one)) != s || p != s + 1 || calls != 11) ? true : false);
  checks.fail_if("memcmp", (__builtin_memcmp(p++, s + 1, (++calls, one)) != 0 || p != s + 2 || calls != 12) ? true : false);

  const int words[] = {1, 2, 3, 0x100};
  checks.fail_if("find-in", (find_in(words, 3, 4 * one) != words + 2) ? true : false);

  // The libycxx reduction from #776.
  const char abc[] = "abc";
  const int final_status = __builtin_memchr(abc, 'b', 3) == abc + 1 && __builtin_memcmp(abc, "abd", 3) < 0 ? 0 : 50;
  checks.check("memchr-abc", final_status == 0);
  return final_status;
}

int main(int argc, char** argument_values) {
  Coverage checks;
  const int status = exercise(checks, argc, argument_values);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
