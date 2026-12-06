// CHECKS: p-value-r p-value-r-2 f-value
#include "../coverage-checks.h"
// [class.compare.default]/5: a class that declares a defaulted three-way comparison operator
// function and no `operator==` gets an implicitly declared defaulted `operator==`, a member or a
// friend as the `<=>` is.
#include "inputs/compare.hpp"

struct P {
    int x, y;
    auto operator<=>(const P&) const = default;
};
static_assert(P{1, 2} == P{1, 2} && P{1, 2} != P{1, 3});

struct F {
    int v;
    friend constexpr auto operator<=>(const F&, const F&) = default;
};
static_assert(F{1} == F{1} && F{1} != F{2});

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
    P p{1, 2}, r{1, 2};
    F f{3}, g{4};
    checks.check("p-value-r", bool(p == r));
    checks.check("p-value-r-2", bool(!(p != r)));
    checks.check("f-value", bool(f != g));
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
