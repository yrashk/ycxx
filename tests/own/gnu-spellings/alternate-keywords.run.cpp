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

int main() {
  __asm__ __volatile__("" ::: "memory");
  __asm __volatile("" ::: "memory");
  if (bswap16(0x0100) != 1) return 1;
  if (id(7) != 7) return 2;
  if (inline_twice(3) != 6) return 3;
  if (c1 + c2 + sc + si + v1 + v2 != 7) return 4;
  if (renamed(1) != 2) return 5;
  return 0;
}
