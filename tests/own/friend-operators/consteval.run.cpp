// CHECKS: n-c sum neg-v sizeof-array
#include "../coverage-checks.h"
// #1178, [dcl.constexpr], [expr.const], [class.friend]/6: consteval hidden friends.
// EXIT: 0
namespace n {
struct C {
    int v;
    enum class E : unsigned { a = 1, b = 2 };
    friend consteval C operator~(const C& c) { return {-c.v}; }
    friend consteval bool operator!(C c) { return c.v == 0; }
    friend consteval int operator*(const C& c) { return c.v; }
    friend consteval C& operator++(C& c) { ++c.v; return c; }
    friend consteval C& operator+=(C& c, int i) { c.v += i; return c; }
    friend consteval E operator~(E e) { return E(~unsigned(e) & 3); }
};
template <class T> struct D {
    T t;
    friend consteval T operator+(const D& d) { return d.t + 1; }
};
}
consteval int sum() {
    n::C c{1};
    (++c += 5) += 6;
    return *c;
}
static_assert(*~n::C{4} == -4 && !n::C{0} && sum() == 13);
constexpr n::C neg = ~n::C{8};
static_assert(~n::C::E::a == n::C::E::b);

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
    checks.fail_if("n-c", (*n::C{3} != 3) ? true : false);
    checks.fail_if("sum", (sum() != 13) ? true : false);
    checks.fail_if("neg-v", (neg.v != -8) ? true : false);
    int array[+n::D<int>{2}];
    const int final_status = sizeof(array) == 3 * sizeof(int) ? 0 : 4;
    checks.check("sizeof-array", final_status == 0);
    return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
