// CHECKS: a-value-b a-value-b-2 a-value-c a-value-c-2 q-value-r q-value-s
#include "../coverage-checks.h"
// [class.compare.default], [class.eq]: a defaulted equality operator declared as a member.
struct P {
    int x, y;
    bool operator==(const P&) const = default;
};

struct Q {
    int x;
    P p;
    constexpr bool operator==(const Q&) const = default;
};

static_assert(noexcept(P{1, 2} == P{1, 2}));
static_assert(P{1, 2} == P{1, 2});
static_assert(P{1, 2} != P{1, 3});
static_assert(Q{1, {2, 3}} == Q{1, {2, 3}});
static_assert(Q{1, {2, 3}} != Q{1, {2, 4}});

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
    P a{1, 2}, b{1, 2}, c{1, 3};
    Q q{1, {2, 3}}, r{1, {2, 3}}, s{1, {2, 4}};
    checks.check("a-value-b", bool(a == b));
    checks.check("a-value-b-2", bool(!(a != b)));
    checks.check("a-value-c", bool(a != c));
    checks.check("a-value-c-2", bool(!(a == c)));
    checks.check("q-value-r", bool(q == r));
    checks.check("q-value-s", bool(q != s));
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
