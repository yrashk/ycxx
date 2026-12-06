// CHECKS: d-quot twice ffs-twice w-v64 m-get ns-k
#include "../coverage-checks.h"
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

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  lld_t d{7, 1};
  wide w{};
  w.v64 = 5;
  Mutex m{2, {3}, 4};
  ns::Pair p{1, 2};
  checks.fail_if("d-quot", (d.quot + d.rem != 8) ? true : false);
  checks.fail_if("twice", (twice(21) != 42) ? true : false);
  checks.fail_if("ffs-twice", (ffs_twice(9) != 2) ? true : false);
  checks.fail_if("w-v64", (w.v64 != 5) ? true : false);
  checks.fail_if("m-get", (m.get() != 5 || m.count != 4 || Mutex::zero() != 0) ? true : false);
  checks.fail_if("ns-k", (ns::k + p.a + p.b != 6) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
