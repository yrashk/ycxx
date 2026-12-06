// CHECKS: e-e e-result e-3 e-e-2 e-e-3 e-e-4 e-e-5 e-e-6 e-e-7 e-e-8 e-e-9 e-e-10 e-e-11 e-e-12
#include "../coverage-checks.h"
// #1178, [over.unary], [over.assign], [over.inc], [basic.lookup.argdep]/3: every operator of the
// feature on a nested scoped enumeration, at run time and in constant expressions.
// EXIT: 0
struct Host {
    enum class E : unsigned char { zero, one, two, three, four, eight = 8 };
    friend constexpr int operator+(E e) { return int(e); }
    friend constexpr E operator~(E e) { return E(~unsigned(e) & 15u); }
    friend constexpr bool operator!(E e) { return e == E::zero; }
    friend constexpr int operator*(E e) { return int(e) * 100; }
    friend constexpr E& operator++(E& e) { return e = E(int(e) + 1); }
    friend constexpr E& operator--(E& e) { return e = E(int(e) - 1); }
    friend constexpr E& operator+=(E& e, int n) { return e = E(int(e) + n); }
    friend constexpr E& operator-=(E& e, int n) { return e = E(int(e) - n); }
    friend constexpr E& operator*=(E& e, int n) { return e = E(int(e) * n); }
    friend constexpr E& operator/=(E& e, int n) { return e = E(int(e) / n); }
    friend constexpr E& operator%=(E& e, int n) { return e = E(int(e) % n); }
    friend constexpr E& operator<<=(E& e, int n) { return e = E(int(e) << n); }
    friend constexpr E& operator>>=(E& e, int n) { return e = E(int(e) >> n); }
    friend constexpr E& operator&=(E& e, E f) { return e = E(int(e) & int(f)); }
    friend constexpr E& operator|=(E& e, E f) { return e = E(int(e) | int(f)); }
    friend constexpr E& operator^=(E& e, E f) { return e = E(int(e) ^ int(f)); }
};

using E = Host::E;
static_assert(+E::three == 3 && ~E::one == E(14) && !E::zero && !!E::one && *E::two == 200);

using Coverage = ycxx_test::Checks<14>;

constexpr int check(Coverage* checks = nullptr) {
    E e = E::one;
    if (Coverage::fail_if(checks, "e-e", bool(++e != E::two)) && !checks) return 1;
    if (Coverage::fail_if(checks, "e-result", bool(--e != E::one)) && !checks) return 2;
    if (Coverage::fail_if(checks, "e-3", bool(+ ++ ++e != 3)) && !checks) return 3;
    if (Coverage::fail_if(checks, "e-e-2", bool((e += 5) != E::eight)) && !checks) return 4;
    if (Coverage::fail_if(checks, "e-e-3", bool((e -= 2) != E(6))) && !checks) return 5;
    if (Coverage::fail_if(checks, "e-e-4", bool((e *= 2) != E(12))) && !checks) return 6;
    if (Coverage::fail_if(checks, "e-e-5", bool((e /= 4) != E::three)) && !checks) return 7;
    if (Coverage::fail_if(checks, "e-e-6", bool((e %= 2) != E::one)) && !checks) return 8;
    if (Coverage::fail_if(checks, "e-e-7", bool((e <<= 3) != E::eight)) && !checks) return 9;
    if (Coverage::fail_if(checks, "e-e-8", bool((e >>= 1) != E::four)) && !checks) return 10;
    if (Coverage::fail_if(checks, "e-e-9", bool((e |= E::three) != E(7))) && !checks) return 11;
    if (Coverage::fail_if(checks, "e-e-10", bool((e &= ~E::one) != E(6))) && !checks) return 12;
    if (Coverage::fail_if(checks, "e-e-11", bool((e ^= E::four) != E::two)) && !checks) return 13;
    if (Coverage::fail_if(checks, "e-e-12", bool(&(++e) != &e || e != E::three)) && !checks) return 14;
    return 0;
}
static_assert(check() == 0);

int main() {
  Coverage checks;
  const int status = check(&checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
