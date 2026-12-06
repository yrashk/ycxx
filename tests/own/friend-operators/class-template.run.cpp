// CHECKS: i-value-5 l-result i-value-true i-value-7 i-value-9 i-value-20 l-result-20 unsigned-f
// CHECKS: n-result b-result n-box
#include "../coverage-checks.h"
// #1178, [temp.friend], [temp.inst]: hidden friend operators of class template specializations,
// with a member enumeration, and partial and explicit specializations.
// EXIT: 0
namespace n {
template <class T>
class Num {
    T v;

public:
    enum class Flag : unsigned { a = 1, b = 2 };
    constexpr Num(T t) : v(t) {}
    constexpr T get() const { return v; }
    friend constexpr Num operator+(const Num& x) { return x; }
    friend constexpr Num operator~(const Num& x) { return Num(~x.v); }
    friend constexpr bool operator!(const Num& x) { return !x.v; }
    friend constexpr T& operator*(Num& x) { return x.v; }
    friend constexpr T operator&(Num x) { return x.v; }
    friend constexpr Num& operator++(Num& x) { ++x.v; return x; }
    friend constexpr Num& operator--(Num& x) { --x.v; return x; }
    friend constexpr Num& operator+=(Num& x, const Num& y) { x.v += y.v; return x; }
    friend constexpr Num& operator<<=(Num& x, int n) { x.v <<= n; return x; }
    friend constexpr Flag operator~(Flag f) { return Flag(~unsigned(f) & 3); }
    friend constexpr Flag& operator|=(Flag& f, Flag g) { return f = Flag(unsigned(f) | unsigned(g)); }
};

template <class T>
struct Num<T*> {
    friend constexpr int operator~(const Num&) { return -7; }
};
template <>
struct Num<bool> {
    friend constexpr int operator~(Num) { return -8; }
    friend constexpr int operator%=(Num&, Num) { return 9; }
};

template <class T> struct Box { T t; };
struct Arg {
    int v;
    // Found for Box<Arg>: the classes of template type arguments are associated.
    friend constexpr int operator!(const Box<Arg>& b) { return b.t.v + 1; }
};
}

using Coverage = ycxx_test::Checks<11>;

constexpr int check(Coverage* checks = nullptr) {
    n::Num<int> i(5);
    n::Num<long> l(6);
    if (Coverage::fail_if(checks, "i-value-5", bool((+i).get() != 5)) && !checks) return 1;
    if (Coverage::fail_if(checks, "l-result", bool((~l).get() != ~6L)) && !checks) return 2;
    if (Coverage::fail_if(checks, "i-value-true", bool(!i || !n::Num<int>(0) != true))) return 3;
    *i = 7;
    if (Coverage::fail_if(checks, "i-value-7", bool(&i != 7)) && !checks) return 4;
    if (Coverage::fail_if(checks, "i-value-9", bool((++++i).get() != 9 || (--l).get() != 5)) && !checks) return 5;
    if (Coverage::fail_if(checks, "i-value-20", bool(((i += i) += n::Num<int>(2)).get() != 20)) && !checks) return 6;
    if (Coverage::fail_if(checks, "l-result-20", bool((l <<= 2).get() != 20)) && !checks) return 7;
    auto f = n::Num<char>::Flag::a;
    f |= ~f;
    if (Coverage::fail_if(checks, "unsigned-f", bool(unsigned(f) != 3)) && !checks) return 8;
    if (Coverage::fail_if(checks, "n-result", bool(~n::Num<int*>() != -7)) && !checks) return 9;
    n::Num<bool> b;
    if (Coverage::fail_if(checks, "b-result", bool(~b != -8 || (b %= b) != 9)) && !checks) return 10;
    if (Coverage::fail_if(checks, "n-box", bool(!n::Box<n::Arg>{{4}} != 5)) && !checks) return 12;
    return 0;
}
static_assert(__is_same(decltype(&n::Num<short>(1)), short));

int main() {
  Coverage checks;
  const int status = check(&checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
