// #791: a leading GNU `__extension__` is accepted on every declaration form glibc writes it on:
// `typedef struct` (stdlib.h's `lldiv_t`), an `extern` function declaration (wchar.h's
// `wcstoll`), one in a C-linkage block (strings.h's `ffsll`), and struct and union members
// (bits/atomic_wide_counter.h, bits/pthreadtypes.h). The marker changes nothing else.
__extension__ typedef struct { long long int quot; long long int rem; } lld_t;
__extension__ extern long long int twice(long long int);
extern "C" {
__extension__ extern int ffs_like(long long int);
__extension__ __extension__ int ffs_twice(long long int);
}
namespace ns {
__extension__ inline constexpr int k = 3;
__extension__ struct Pair { int a, b; };
}
typedef union {
  __extension__ unsigned long long int v64;
  struct { unsigned int lo, hi; } v32;
} wide;
struct Mutex {
  int lock;
  __extension__ union { int spins; short elision; };
  __extension__ unsigned long long int count;
  __extension__ int get() const { return lock + spins; }
  __extension__ static int zero() { return 0; }
};

long long int twice(long long int x) { return 2 * x; }
extern "C" int ffs_like(long long int x) { return x == 0 ? 0 : 1; }
extern "C" int ffs_twice(long long int x) { return 2 * ffs_like(x); }

int main() {
  lld_t d{7, 1};
  wide w{};
  w.v64 = 5;
  Mutex m{2, {3}, 4};
  ns::Pair p{1, 2};
  if (d.quot + d.rem != 8) return 1;
  if (twice(21) != 42) return 2;
  if (ffs_twice(9) != 2) return 3;
  if (w.v64 != 5) return 4;
  if (m.get() != 5 || m.count != 4 || Mutex::zero() != 0) return 5;
  if (ns::k + p.a + p.b != 6) return 6;
  return 0;
}
