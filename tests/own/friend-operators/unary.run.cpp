// CHECKS: p-value-7 c-value-6 p-value-108 p-result p-value p-value-16 c-value-212 h-result
// CHECKS: h-ptr-1 h-ptr-1-2 n-value
#include "../coverage-checks.h"
// #1178, [over.unary], [class.friend]/6-7: unary + ~ ! * & as hidden friends of a class, nested
// in one another, in conditions, on subobjects and array elements.
// EXIT: 0
namespace n {
class P {
    int v;

public:
    constexpr P(int i) : v(i) {}
    friend constexpr P operator+(const P& p) { return P(p.v + 100); }
    friend constexpr P operator~(const P& p) { return P(~p.v); }
    friend constexpr bool operator!(const P& p) { return p.v == 0; }
    friend constexpr int& operator*(P& p) { return p.v; }
    friend constexpr const int& operator*(const P& p) { return p.v; }
    friend constexpr long operator&(const P& p) { return p.v * 2L; }
};
}

struct Holder {
    n::P a[2];
    n::P* ptr;
};

static_assert(*+n::P(1) == 101 && *~n::P(0) == -1 && !n::P(0) && !!n::P(1) && &n::P(4) == 8);
static_assert(__is_same(decltype(&n::P(1)), long));
static_assert(__is_same(decltype(!n::P(1)), bool));

using Coverage = ycxx_test::Checks<11>;

static int exercise(Coverage& checks) {
    n::P p(5);
    const n::P c(6);
    *p = 7;
    checks.fail_if("p-value-7", (*p != 7) ? true : false);
    checks.fail_if("c-value-6", (*c != 6) ? true : false);
    static_assert(__is_same(decltype(*p), int&) && __is_same(decltype(*c), const int&));
    ++*p;
    checks.fail_if("p-value-108", (*+p != 108) ? true : false);
    checks.fail_if("p-result", (*~~p != 8) ? true : false);
    checks.fail_if("p-value", (!p) ? true : false);
    checks.fail_if("p-value-16", (&p != 16) ? true : false);
    checks.fail_if("c-value-212", (&+c != 212) ? true : false);
    Holder h{{n::P(1), n::P(2)}, nullptr};
    h.ptr = h.a;
    checks.fail_if("h-result", (*~h.a[1] != -3) ? true : false);
    // A pointer operand is not of class type: the built-in operators apply.
    checks.fail_if("h-ptr-1", (*(*h.ptr) != 1 || !h.ptr) ? true : false);
    checks.fail_if("h-ptr-1-2", (**h.ptr != 1 || *(h.ptr[1]) != 2) ? true : false);
    *h.a[0] = 0;
    int n = !h.a[0] ? 1 : 2;
    while (!h.a[0]) *h.a[0] = 3;
    const int final_status = n == 1 && *h.a[0] == 3 ? 0 : 11;
    checks.check("n-value", final_status == 0);
    return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
