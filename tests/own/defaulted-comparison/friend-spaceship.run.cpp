// CHECKS: operator-negative-1 operator-1
#include "../coverage-checks.h"
// [class.friend], [over.binary], [basic.lookup.argdep]: a three-way comparison operator function
// defined as a hidden friend, as <compare>'s comparison categories declare theirs; called by name
// (the `<=>` expression itself is #295).
struct Zero {
    constexpr Zero(int) {}
};
struct Ord {
    signed char v;
    friend constexpr Ord operator<=>(Ord o, Zero) noexcept { return o; }
    friend constexpr Ord operator<=>(Zero, Ord o) noexcept { return Ord{static_cast<signed char>(-o.v)}; }
};

static_assert(operator<=>(Ord{1}, 0).v == 1);
static_assert(operator<=>(0, Ord{1}).v == -1);

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
    Ord o{-1};
    checks.check("operator-negative-1", bool(operator<=>(o, 0).v == -1));
    checks.check("operator-1", bool(operator<=>(0, o).v == 1));
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
