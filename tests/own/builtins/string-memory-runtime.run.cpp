// CHECKS: strchr-s strchr-null strchr-s-2 strchr-s-3 strrchr-s strrchr-null strrchr-s-2 strpbrk
// CHECKS: strpbrk-null-nullptr strpbrk-null-nullptr-2 strstr-s strstr-null strstr-s-2 s-1
// CHECKS: memset-d d-0-x d-0-x-2 memcpy-d strstr-d memcpy-d-2 memmove-s s-0 memmove-s-2
// CHECKS: strstr-s-3 fill words-0 strchr-s-4 memset-s strchr-t strstr-t t-3
#include "../coverage-checks.h"
// __builtin_strchr, __builtin_strpbrk, __builtin_strrchr, __builtin_strstr, __builtin_memset,
// __builtin_memcpy and __builtin_memmove behave as the C library's functions
// (docs/EXTENSIONS.md): searched characters convert to char, the terminating NUL can be found,
// memset stores its value converted to unsigned char, and memmove copies overlapping ranges.
using Size = decltype(sizeof(0));

// As libycxx's `<cstring>` wraps them (`include/cstring`).
inline const char* find(const char* s, int c) noexcept { return __builtin_strchr(s, c); }
inline char* find(char* s, int c) noexcept { return __builtin_strchr(s, c); }

template <class T>
T* fill(T* p, int value, Size n) {
  return static_cast<T*>(__builtin_memset(p, value, n * sizeof(T)));
}

using Coverage = ycxx_test::Checks<31>;

static int exercise(Coverage& checks, int argc, char**) {
  // `argc` keeps the lengths and values out of constant folding.
  const int one = argc;
  char s[] = "abcabc";
  const char* const cs = s;

  checks.fail_if("strchr-s", (__builtin_strchr(s, 'c' * one) != s + 2) ? true : false);
  checks.fail_if("strchr-null", (__builtin_strchr(cs, 'z' * one) != nullptr) ? true : false);
  checks.fail_if("strchr-s-2", (__builtin_strchr(cs, 0 * one) != s + 6) ? true : false);          // the terminating NUL
  checks.fail_if("strchr-s-3", (__builtin_strchr(cs, ('b' + 256) * one) != s + 1) ? true : false); // converted to char
  checks.fail_if("strrchr-s", (__builtin_strrchr(s, 'a' * one) != s + 3) ? true : false);
  checks.fail_if("strrchr-null", (__builtin_strrchr(cs, 'z' * one) != nullptr) ? true : false);
  checks.fail_if("strrchr-s-2", (__builtin_strrchr(cs, 0 * one) != s + 6) ? true : false);
  checks.fail_if("strpbrk", (__builtin_strpbrk(s, "cb" + (one - 1)) != s + 1) ? true : false);
  checks.fail_if("strpbrk-null-nullptr", (__builtin_strpbrk(cs, "xyz" + (one - 1)) != nullptr) ? true : false);
  checks.fail_if("strpbrk-null-nullptr-2", (__builtin_strpbrk(cs, "" + (one - 1)) != nullptr) ? true : false);
  checks.fail_if("strstr-s", (__builtin_strstr(s, "ca" + (one - 1)) != s + 2) ? true : false);
  checks.fail_if("strstr-null", (__builtin_strstr(cs, "cba" + (one - 1)) != nullptr) ? true : false);
  checks.fail_if("strstr-s-2", (__builtin_strstr(cs, "" + (one - 1)) != s) ? true : false);       // the empty string is at s

  // The `char*` result writes through, as C's does.
  *__builtin_strchr(cs, 'b' * one) = 'B';
  checks.fail_if("s-1", (s[1] != 'B' || find(cs, 'B') != s + 1) ? true : false);
  *find(s, 'B') = 'b';

  char d[8];
  checks.fail_if("memset-d", (__builtin_memset(d, 'x' * one, sizeof d) != d) ? true : false);
  checks.fail_if("d-0-x", (d[0] != 'x' || d[7] != 'x') ? true : false);
  __builtin_memset(d + 1, (0x100 + '-') * one, 2 * one);  // converted to unsigned char
  checks.fail_if("d-0-x-2", (d[0] != 'x' || d[1] != '-' || d[2] != '-' || d[3] != 'x') ? true : false);
  checks.fail_if("memcpy-d", (__builtin_memcpy(d, s, 7 * one) != d) ? true : false);
  checks.fail_if("strstr-d", (__builtin_strstr(d, "abcabc") != d || d[6] != '\0') ? true : false);
  checks.fail_if("memcpy-d-2", (__builtin_memcpy(d, s, 0 * one) != d) ? true : false);

  // memmove copies as if through a temporary, in either direction.
  checks.fail_if("memmove-s", (__builtin_memmove(s + 1, s, 3 * one) != s + 1) ? true : false);  // "aabcbc"
  checks.fail_if("s-0", (s[0] != 'a' || s[1] != 'a' || s[2] != 'b' || s[3] != 'c' || s[4] != 'b') ? true : false);
  checks.fail_if("memmove-s-2", (__builtin_memmove(s, s + 2, 4 * one) != s) ? true : false);       // "bcbcbc"
  checks.fail_if("strstr-s-3", (__builtin_strstr(s, "bcbcbc") != s) ? true : false);

  int words[4] = {1, 2, 3, 4};
  checks.fail_if("fill", (fill(words, 0, 4 * one) != words || words[0] != 0 || words[3] != 0) ? true : false);
  int more[4] = {5, 6, 7, 8};
  __builtin_memcpy(words, more, sizeof more);
  checks.fail_if("words-0", (words[0] != 5 || words[3] != 8) ? true : false);

  // Each argument is evaluated once.
  int calls = 0;
  char* p = s;
  checks.fail_if("strchr-s-4", (__builtin_strchr(p++, (++calls, 'c')) != s + 1 || p != s + 1 || calls != 1) ? true : false);
  checks.fail_if("memset-s", (__builtin_memset(p++, (calls += 10, 'q'), (++calls, 1)) != s + 1 || p != s + 2 || calls != 12) ? true : false);

  // The reduction from #1093.
  char t[] = "abcabc";
  char u[4];
  __builtin_memset(u, 0, sizeof u);
  __builtin_memcpy(u, t, 3);
  checks.fail_if("strchr-t", (__builtin_strchr(t, 'c') != t + 2 || __builtin_strrchr(t, 'a') != t + 3 || u[2] != 'c') ? true : false);
  checks.fail_if("strstr-t", (__builtin_strstr(t, "ca") != t + 2 || __builtin_strpbrk(t, "cb") != t + 1) ? true : false);
  __builtin_memmove(t + 1, t, 3);  // "aabcbc"
  const int final_status = t[3] == 'c' ? 0 : 62;
  checks.check("t-3", final_status == 0);
  return final_status;
}

int main(int argc, char** argument_values) {
  Coverage checks;
  const int status = exercise(checks, argc, argument_values);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
