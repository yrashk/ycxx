// CHECKS: n-early c-value n-operator c-value-0 k-value
#include "../coverage-checks.h"
// #1178, [class.friend]/6, [namespace.memdef]/3: hidden friends declared in a class and defined
// later at namespace scope; ordinary and qualified lookup find them only from there on.
// EXIT: 0
namespace n {
class C {
    int v;
    static constexpr int bias = 5;

public:
    enum Kind : unsigned { none, some };
    constexpr explicit C(int i) : v(i) {}
    friend int operator~(const C&);
    friend bool operator!(const C&);
    friend constexpr C& operator++(C&);
    friend C& operator<<=(C&, int);
    friend C& operator^=(C& a, const C& b) noexcept;
    friend Kind& operator|=(Kind&, Kind) noexcept;
    friend constexpr int operator*(C);
};

// Declared, not yet defined: argument-dependent lookup finds them.
int early(C& c) { return ~(++c <<= 2); }
static_assert(noexcept(*static_cast<C*>(nullptr) ^= *static_cast<C*>(nullptr)));

int operator~(const C& c) { return c.v + C::bias; }
bool operator!(const C& c) { return c.v == 0; }
constexpr C& operator++(C& c) { ++c.v; return c; }
C& operator<<=(C& c, int n) { c.v <<= n; return c; }
C& operator^=(C& a, const C& b) noexcept { a.v ^= b.v; return a; }
C::Kind& operator|=(C::Kind& a, C::Kind b) noexcept { return a = C::Kind(unsigned(a) | unsigned(b)); }
constexpr int operator*(C c) { return c.v; }
}

constexpr int folded() { n::C c(1); return *++c; }
static_assert(folded() == 2);

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
    n::C c(1);
    checks.fail_if("n-early", (n::early(c) != 13) ? true : false);
    if (checks.fail_if("c-value", (!c) ? true : false))
      return 2;
    checks.fail_if("n-operator", (n::operator~(c) != 13) ? true : false);
    c ^= n::C(8);
    checks.fail_if("c-value-0", (*c != 0 || !!c) ? true : false);
    n::C::Kind k = n::C::none;
    k |= n::C::some;
    const int final_status = k == n::C::some ? 0 : 5;
    checks.check("k-value", final_status == 0);
    return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
