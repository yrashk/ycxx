// CHECKS: x-pair-lo x-pair-hi y-pair-hi x-spare-hi
#include "../../coverage-checks.h"
// [class.pre], [class.nest], [dcl.init.aggr]: named data members with unnamed nested class types (#1646).

struct Outer {
  struct {
    short lo, hi;
  } pair;
  struct {
    short lo, hi;
  } spare;
};

union Storage {
  struct {
    short lo, hi;
  } pair;
  int word;
};

static_assert(sizeof(Outer::pair) == 2 * sizeof(short));
static_assert(alignof(decltype(Outer::pair)) == alignof(short));
static_assert(sizeof(Outer) == 4 * sizeof(short));
static_assert(sizeof(Storage) == sizeof(int));
static_assert(!__is_same(decltype(Outer::pair), decltype(Outer::spare)));
static_assert(!__is_same(decltype(Outer::pair), decltype(Storage::pair)));
static_assert(__is_trivially_copyable(decltype(Outer::pair)));

constexpr Outer cx{{19, 23}, {1, 2}};
static_assert(cx.pair.lo == 19 && cx.pair.hi == 23 && cx.spare.lo == 1 && cx.spare.hi == 2);

constexpr Storage cy{{23, 19}};
static_assert(cy.pair.lo == 23 && cy.pair.hi == 19);

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  Outer x{{19, 23}, {3, 4}};
  Storage y{{23, 19}};
  checks.check("x-pair-lo", bool(x.pair.lo + y.pair.lo == 42));
  checks.check("x-pair-hi", bool(x.pair.hi == 23));
  checks.check("y-pair-hi", bool(y.pair.hi == 19));
  checks.check("x-spare-hi", bool(x.spare.hi == 4));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
