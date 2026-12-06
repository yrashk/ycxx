// CHECKS: bswap16 id inline-twice c1 renamed
#include "../coverage-checks.h"
// #1904: GNU alternate keyword spellings, as glibc writes them (`static __inline` in
// bits/byteswap.h and bits/uintn-identity.h), are the keywords they name ([dcl.inline],
// [dcl.type.cv], [dcl.type.simple], [dcl.asm]).
static __inline unsigned short bswap16(unsigned short x) { return (unsigned short)((x >> 8) | (x << 8)); }
static __inline__ unsigned id(unsigned x) { return x; }
__inline int inline_twice(int x) { return 2 * x; }

__const int c1 = 1;
__const__ int c2 = 2;
__signed char sc = -3;
__signed__ int si = -4;
__volatile int v1 = 5;
__volatile__ int v2 = 6;

extern "C" int renamed(int) __asm__("ycxx_gnu_spellings_renamed");
extern "C" int renamed(int x) { return x + 1; }

static_assert(__is_same(decltype(c1), const int));
static_assert(__is_same(decltype(c2), const int));
static_assert(__is_same(decltype(sc), signed char));
static_assert(__is_same(decltype(si), int));
static_assert(__is_same(decltype(v1), volatile int));
static_assert(__is_same(decltype(v2), volatile int));

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  __asm__ __volatile__("" ::: "memory");
  __asm __volatile("" ::: "memory");
  checks.fail_if("bswap16", (bswap16(0x0100) != 1) ? true : false);
  checks.fail_if("id", (id(7) != 7) ? true : false);
  checks.fail_if("inline-twice", (inline_twice(3) != 6) ? true : false);
  checks.fail_if("c1", (c1 + c2 + sc + si + v1 + v2 != 7) ? true : false);
  checks.fail_if("renamed", (renamed(1) != 2) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
