// CHECKS: left right init
#include "../coverage-checks.h"
// #1178, [expr.prim.fold], [over.match.oper]: hidden compound-assignment friends as fold operators.
// EXIT: 0
namespace n {
struct Acc {
    int v;
    friend constexpr Acc& operator+=(Acc& a, int i) { a.v = a.v * 10 + i; return a; }
    friend constexpr Acc& operator|=(Acc& a, const Acc& b) { a.v |= b.v; return a; }
    friend constexpr int operator>>=(Acc a, int& out) { return out = a.v; }
};
}
template <class T, class... Us> constexpr T& left(T& t, const Us&... us) { return (t += ... += us); }
template <class... Ts> constexpr auto& right(Ts&... ts) { return (ts |= ...); }
template <class... Ts> constexpr int init(int& out, const Ts&... ts) { return (ts >>= ... >>= out); }

using Coverage = ycxx_test::Checks<3>;

constexpr int check(Coverage* checks = nullptr) {
    n::Acc a{0};
    if (Coverage::fail_if(checks, "left", bool(&left(a, 1, 2, 3) != &a || a.v != 123)) && !checks) return 1;
    n::Acc x{1}, y{2}, z{4};
    if (Coverage::fail_if(checks, "right", bool(right(x, y, z).v != 7 || y.v != 6 || z.v != 4)) && !checks) return 2;
    int out = 0;
    if (Coverage::fail_if(checks, "init", bool(init(out, z) != 4 || out != 4)) && !checks) return 3;
    return 0;
}
static_assert(check() == 0);

int main() {
  Coverage checks;
  const int status = check(&checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
