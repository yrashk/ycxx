// CHECKS: n-f n-o-less-v n-inner-p-w q-z
#include "../coverage-checks.h"
// A qualified definition binds its name in its target scope, not where it appears
// ([dcl.meaning.general]): `O::less` declares nothing in `n`, so `less<>` names the class
// template (#1817).
namespace n {
struct O {
  static const O less;
  static int count;
  int v;
};
inline constexpr O O::less{1};
int O::count = 2;
template <class T = void> struct less {
  bool operator()(int a, int b) const { return a < b; }
};
int count() { return 3; }
template <class T> int f(T t) { return less<>{}(t, 2) ? 0 : 1; }
int g() { return less<int>{}(1, 2) && count() == 3 ? 0 : 1; }
namespace inner {
struct P { static int w; };
}  // namespace inner
int inner::P::w = 4;
int w() { return 5; }
}  // namespace n
struct Q { static int z; };
int Q::z = 6;
template <class T> struct z { int v = 7; };
using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  checks.fail_if("n-f", (n::f(1) != 0 || n::g() != 0) ? true : false);
  checks.fail_if("n-o-less-v", (n::O::less.v != 1 || n::O::count != 2) ? true : false);
  checks.fail_if("n-inner-p-w", (n::inner::P::w != 4 || n::w() != 5) ? true : false);
  checks.fail_if("q-z", (Q::z != 6 || z<int>{}.v != 7) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
