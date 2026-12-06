// CHECKS: address-16 address-0 address-16-2
#include "../coverage-checks.h"
// REQUIRES: run
// GNU aligned after a class definition, as <mach/arm/_structs.h> writes it: at least N.
struct Z { char z[16][256]; } __attribute__((aligned(4)));
struct P { char p[16][256 / 8]; } __attribute__((__aligned__(4)));
struct W { char c; } __attribute__((aligned(16)));
struct Weak { long long v; } __attribute__((aligned(2)));
typedef struct { char c[3]; } __attribute__((aligned(8))) T;
struct Var { short s; } __attribute__((aligned(8))) var;

static_assert(alignof(Z) == 4 && sizeof(Z) == 4096);
static_assert(alignof(P) == 4 && sizeof(P) == 512);
static_assert(alignof(W) == 16 && sizeof(W) == 16);
static_assert(alignof(Weak) == 8 && sizeof(Weak) == 8);
static_assert(alignof(T) == 8 && sizeof(T) == 8);
static_assert(alignof(Var) == 8 && sizeof(var) == 8);

struct Holder { char c; W w; };
static_assert(alignof(Holder) == 16 && sizeof(Holder) == 32);

unsigned long long address(const void* p) { return reinterpret_cast<unsigned long long>(p); }

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  W w[2];
  Holder h;
  checks.fail_if("address-16", (address(&w[1]) - address(&w[0]) != 16) ? true : false);
  checks.fail_if("address-0", (address(&h.w) % 16 != 0) ? true : false);
  const int final_status = address(&h.w) - address(&h) == 16 ? 0 : 3;
  checks.check("address-16-2", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
