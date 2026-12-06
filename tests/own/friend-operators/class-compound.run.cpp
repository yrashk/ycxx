// CHECKS: a-value-13 a-value-18 a-value-15 a-value-30 a-value-10 a-value-1 a-result a-value-2
// CHECKS: a-value-3 a-value-2-2 a-value-1-2 x-get-6 x-get-24
#include "../coverage-checks.h"
// #1178, [over.assign], [over.binary], [class.friend]/6-7: all ten compound assignments as hidden
// friends of a class, returning a reference to the left operand, and chained.
// EXIT: 0
namespace n {
class V {
    int v;

public:
    constexpr explicit V(int i) : v(i) {}
    constexpr int get() const { return v; }
    friend constexpr V& operator+=(V& a, const V& b) { a.v += b.v; return a; }
    friend constexpr V& operator-=(V& a, const V& b) { a.v -= b.v; return a; }
    friend constexpr V& operator*=(V& a, const V& b) { a.v *= b.v; return a; }
    friend constexpr V& operator/=(V& a, const V& b) { a.v /= b.v; return a; }
    friend constexpr V& operator%=(V& a, const V& b) { a.v %= b.v; return a; }
    friend constexpr V& operator<<=(V& a, const V& b) { a.v <<= b.v; return a; }
    friend constexpr V& operator>>=(V& a, const V& b) { a.v >>= b.v; return a; }
    friend constexpr V& operator&=(V& a, const V& b) { a.v &= b.v; return a; }
    friend constexpr V& operator|=(V& a, const V& b) { a.v |= b.v; return a; }
    friend constexpr V& operator^=(V& a, const V& b) { a.v ^= b.v; return a; }
};
}

using Coverage = ycxx_test::Checks<13>;

constexpr int check(Coverage* checks = nullptr) {
    n::V a(10), b(3), c(2);
    static_assert(__is_same(decltype(a += b), n::V&));
    if (Coverage::fail_if(checks, "a-value-13", bool(&(a += b) != &a || a.get() != 13)) && !checks) return 1;
    if (Coverage::fail_if(checks, "a-value-18", bool(&((a += b) += c) != &a || a.get() != 18)) && !checks) return 2;
    if (Coverage::fail_if(checks, "a-value-15", bool((a -= b).get() != 15)) && !checks) return 3;
    if (Coverage::fail_if(checks, "a-value-30", bool((a *= c).get() != 30)) && !checks) return 4;
    if (Coverage::fail_if(checks, "a-value-10", bool((a /= b).get() != 10)) && !checks) return 5;
    if (Coverage::fail_if(checks, "a-value-1", bool((a %= b).get() != 1)) && !checks) return 6;
    if (Coverage::fail_if(checks, "a-result", bool((a <<= b).get() != 8)) && !checks) return 7;
    if (Coverage::fail_if(checks, "a-value-2", bool((a >>= c).get() != 2)) && !checks) return 8;
    if (Coverage::fail_if(checks, "a-value-3", bool((a |= b).get() != 3)) && !checks) return 9;
    if (Coverage::fail_if(checks, "a-value-2-2", bool((a &= c).get() != 2)) && !checks) return 10;
    if (Coverage::fail_if(checks, "a-value-1-2", bool((a ^= b).get() != 1)) && !checks) return 11;
    // Right to left without parentheses.
    n::V x(1), y(2), z(3);
    x += y += z;
    if (Coverage::fail_if(checks, "x-get-6", bool(x.get() != 6 || y.get() != 5 || z.get() != 3)) && !checks) return 12;
    ((x -= y) *= z) <<= z;
    if (Coverage::fail_if(checks, "x-get-24", bool(x.get() != 24)) && !checks) return 13;
    return 0;
}
static_assert(check() == 0);

int main() {
  Coverage checks;
  const int status = check(&checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
