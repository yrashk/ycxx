// CHECKS: operator-3 f-value-4 operator-5 f-value-14 k-value
#include "../coverage-checks.h"
// #1178, [over.oper.general], [basic.lookup.argdep]: hidden friend operators called in function
// notation, with deduced and decltype(auto) return types.
// EXIT: 0
namespace n {
class F {
    int v = 3;

public:
    enum class K { p, q };
    friend auto operator~(const F& f) { return f.v + 0.5; }
    friend decltype(auto) operator*(F& f) { return (f.v); }
    friend auto operator!(const F& f) -> int { return f.v; }
    friend auto& operator^=(F& f, int i) { f.v ^= i; return f; }
    friend constexpr auto operator--(K& k) { return k = K::p; }
};
}

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
    n::F f;
    checks.fail_if("operator-3", (operator~(f) != 3.5 || ~f != 3.5) ? true : false);
    operator*(f) = 4;
    checks.fail_if("f-value-4", (*f != 4 || operator!(f) != 4 || !f != 4) ? true : false);
    checks.fail_if("operator-5", (*operator^=(f, 1) != 5) ? true : false);
    operator^=(f ^= 1, 8) ^= 2;
    checks.fail_if("f-value-14", (*f != 14) ? true : false);
    auto k = n::F::K::q;
    static_assert(__is_same(decltype(operator--(k)), n::F::K));
    operator--(k);
    const int final_status = k == n::F::K::p ? 0 : 5;
    checks.check("k-value", final_status == 0);
    return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
