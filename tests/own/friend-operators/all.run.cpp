// CHECKS: v-value-4 v-result-5 v-value v-value-7 v-get-5 v-value-15 v-result-5-2 v-get-42
// CHECKS: v-get-10 v-get-3 v-get-48 v-get-12 v-get-8 v-get-11 v-get-15 i-value
#include "../coverage-checks.h"
// #1178: hidden friends for every unary operator and compound assignment, on classes.
// EXIT: 0
namespace n {
class V {
  int v;
 public:
  constexpr V(int x) : v(x) {}
  constexpr int get() const { return v; }
  friend constexpr int operator+(const V& x) { return x.v + 1; }
  friend constexpr int operator~(const V& x) { return x.v + 2; }
  friend constexpr bool operator!(const V& x) { return x.v == 3; }
  friend constexpr int& operator*(V& x) { return x.v; }
  friend constexpr int operator&(const V& x) { return x.v + 4; }
  friend constexpr V& operator++(V& x) { x.v += 10; return x; }
  friend constexpr V& operator--(V& x) { x.v -= 10; return x; }
  friend constexpr V& operator+=(V& x, V y) { x.v += y.v; return x; }
  friend constexpr V& operator-=(V& x, V y) { x.v -= y.v; return x; }
  friend constexpr V& operator*=(V& x, V y) { x.v *= y.v; return x; }
  friend constexpr V& operator/=(V& x, V y) { x.v /= y.v; return x; }
  friend constexpr V& operator%=(V& x, V y) { x.v %= y.v; return x; }
  friend constexpr V& operator<<=(V& x, int y) { x.v <<= y; return x; }
  friend constexpr V& operator>>=(V& x, int y) { x.v >>= y; return x; }
  friend constexpr V& operator&=(V& x, V y) { x.v &= y.v; return x; }
  friend constexpr V& operator^=(V& x, V y) { x.v ^= y.v; return x; }
  friend constexpr V& operator|=(V& x, V y) { x.v |= y.v; return x; }
  friend constexpr int& operator+=(int& x, V y) { return x += 100 + y.v; }
};
}
using Coverage = ycxx_test::Checks<16>;

constexpr int run(Coverage* checks = nullptr) {
  n::V v(3);
  if (Coverage::fail_if(checks, "v-value-4", bool(+v != 4)) && !checks) return 1;
  if (Coverage::fail_if(checks, "v-result-5", bool(~v != 5)) && !checks) return 2;
  if (Coverage::fail_if(checks, "v-value", bool(!!v))) return 3;
  if (Coverage::fail_if(checks, "v-value-7", bool(&v != 7)) && !checks) return 4;
  *v = 5;
  if (Coverage::fail_if(checks, "v-get-5", bool(v.get() != 5)) && !checks) return 5;
  if (Coverage::fail_if(checks, "v-value-15", bool((++v).get() != 15)) && !checks) return 6;
  if (Coverage::fail_if(checks, "v-result-5-2", bool((--v).get() != 5)) && !checks) return 7;
  ((v += 3) -= 1) *= n::V(6);
  if (Coverage::fail_if(checks, "v-get-42", bool(v.get() != 42)) && !checks) return 8;
  v /= 4; if (Coverage::fail_if(checks, "v-get-10", bool(v.get() != 10)) && !checks) return 9;
  v %= 7; if (Coverage::fail_if(checks, "v-get-3", bool(v.get() != 3)) && !checks) return 10;
  v <<= 4; if (Coverage::fail_if(checks, "v-get-48", bool(v.get() != 48)) && !checks) return 11;
  v >>= 2; if (Coverage::fail_if(checks, "v-get-12", bool(v.get() != 12)) && !checks) return 12;
  v &= 9; if (Coverage::fail_if(checks, "v-get-8", bool(v.get() != 8)) && !checks) return 13;
  v ^= 3; if (Coverage::fail_if(checks, "v-get-11", bool(v.get() != 11)) && !checks) return 14;
  v |= 4; if (Coverage::fail_if(checks, "v-get-15", bool(v.get() != 15)) && !checks) return 15;
  int i = 1;
  i += v;
  if (Coverage::fail_if(checks, "i-value", bool(i != 116)) && !checks) return 16;
  return 0;
}
static_assert(run() == 0);
int main() {
  Coverage checks;
  const int status = run(&checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
