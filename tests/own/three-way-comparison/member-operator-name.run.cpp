// CHECKS: a-operator p-operator
#include "../coverage-checks.h"
// [expr.ref], [over.oper.general]: a class member access can name an operator function by its
// operator-function-id, `x.operator<=>(y)` or `p->operator==(y)`.
#include "inputs/compare.hpp"

struct A {
    int v;
    constexpr bool operator==(const A& o) const { return v == o.v; }
    constexpr std::strong_ordering operator<=>(const A& o) const { return v <=> o.v; }
    constexpr int operator()(int i) const { return v + i; }
};

template<class T> concept Member = requires(const T& t) { t.operator<=>(t); };
static_assert(Member<A>);
static_assert(!Member<int>);
static_assert(A{1}.operator<=>(A{2}) < 0);
static_assert(A{3}.operator()(4) == 7);

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
    A a{1}, b{1};
    const A* p = &a;
    checks.check("a-operator", bool(a.operator==(b)));
    checks.check("p-operator", bool(p->operator<=>(b) == 0));
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
