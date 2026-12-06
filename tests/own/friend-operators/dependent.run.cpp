// CHECKS: plus-7 inv-negative-7 no x-get addr inc-22 apply twice plus-a inc-7 inv-later
#include "../coverage-checks.h"
// #1178, [temp.dep.candidate], [temp.point], [basic.lookup.argdep]: dependent operands in function
// templates; the friends of classes defined after the template are found at instantiation.
// EXIT: 0
template <class T> constexpr auto plus(const T& t) { return +t; }
template <class T> constexpr auto inv(T t) { return ~t; }
template <class T> constexpr bool no(const T& t) { return !t; }
template <class T> constexpr decltype(auto) deref(T& t) { return *t; }
template <class T> constexpr auto addr(T& t) { return &t; }
template <class T> constexpr T& inc(T& t) { return ++t; }
template <class T> constexpr T& dec(T& t) { return --t; }
template <class T, class U> constexpr decltype(auto) apply(int op, T& t, const U& u) {
    switch (op) {
    case 0: return t += u;
    case 1: return t -= u;
    case 2: return t *= u;
    case 3: return t /= u;
    case 4: return t %= u;
    case 5: return t <<= u;
    case 6: return t >>= u;
    case 7: return t &= u;
    case 8: return t |= u;
    default: return t ^= u;
    }
}
template <class T> constexpr T twice(T t) { (t += t) += 1; return t; }

namespace later {
class Int {
    int v;

public:
    constexpr Int(int i) : v(i) {}
    constexpr int get() const { return v; }
    friend constexpr int operator+(const Int& x) { return x.v + 1; }
    friend constexpr Int operator~(const Int& x) { return ~x.v; }
    friend constexpr bool operator!(const Int& x) { return x.v == 0; }
    friend constexpr int& operator*(Int& x) { return x.v; }
    friend constexpr char operator&(Int&) { return 'a'; }
    friend constexpr Int& operator++(Int& x) { ++x.v; return x; }
    friend constexpr Int& operator--(Int& x) { --x.v; return x; }
    friend constexpr Int& operator+=(Int& x, const Int& y) { x.v += y.v; return x; }
    friend constexpr Int& operator-=(Int& x, const Int& y) { x.v -= y.v; return x; }
    friend constexpr Int& operator*=(Int& x, const Int& y) { x.v *= y.v; return x; }
    friend constexpr Int& operator/=(Int& x, const Int& y) { x.v /= y.v; return x; }
    friend constexpr Int& operator%=(Int& x, const Int& y) { x.v %= y.v; return x; }
    friend constexpr Int& operator<<=(Int& x, const Int& y) { x.v <<= y.v; return x; }
    friend constexpr Int& operator>>=(Int& x, const Int& y) { x.v >>= y.v; return x; }
    friend constexpr Int& operator&=(Int& x, const Int& y) { x.v &= y.v; return x; }
    friend constexpr Int& operator|=(Int& x, const Int& y) { x.v |= y.v; return x; }
    friend constexpr Int& operator^=(Int& x, const Int& y) { x.v ^= y.v; return x; }
};
struct Host {
    enum class E { a, b, c };
    friend constexpr E operator~(E e) { return e == E::a ? E::c : E::a; }
    friend constexpr E& operator++(E& e) { return e = E(int(e) + 1); }
};
}

using Coverage = ycxx_test::Checks<11>;

constexpr int check(Coverage* checks = nullptr) {
    later::Int x(6);
    if (Coverage::fail_if(checks, "plus-7", bool(plus(x) != 7)) && !checks) return 1;
    if (Coverage::fail_if(checks, "inv-negative-7", bool(inv(x).get() != -7)) && !checks) return 2;
    if (Coverage::fail_if(checks, "no", bool(no(x) || !no(later::Int(0)))) && !checks) return 3;
    deref(x) = 20;
    if (Coverage::fail_if(checks, "x-get", bool(x.get() != 20)) && !checks) return 4;
    if (Coverage::fail_if(checks, "addr", bool(addr(x) != 'a')) && !checks) return 5;
    if (Coverage::fail_if(checks, "inc-22", bool(inc(inc(x)).get() != 22 || dec(x).get() != 21)) && !checks) return 6;
    const int want[] = {24, 18, 63, 7, 0, 168, 2, 1, 23, 22};
    for (int op = 0; op < 10; ++op) {
        later::Int t(21);
        if (Coverage::fail_if(checks, "apply", bool(apply(op, t, later::Int(3)).get() != want[op])) && !checks) return 10 + op;
    }
    if (Coverage::fail_if(checks, "twice", bool(twice(x).get() != 43)) && !checks) return 7;
    // The same templates with arithmetic operands use the built-in operators.
    int i = 6, *p = &i;
    if (Coverage::fail_if(checks, "plus-a", bool(plus('a') != 'a' || inv(5) != -6 || no(1) || deref(p) != 6 || addr(i) != p)) && !checks) return 8;
    if (Coverage::fail_if(checks, "inc-7", bool(inc(i) != 7 || twice(4) != 9)) && !checks) return 9;
    auto e = later::Host::E::a;
    if (Coverage::fail_if(checks, "inv-later", bool(inv(e) != later::Host::E::c || inc(e) != later::Host::E::b)) && !checks) return 30;
    return 0;
}
static_assert(check() == 0);

int main() {
  Coverage checks;
  const int status = check(&checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
