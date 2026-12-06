// CHECKS: a-v b-v c-v v-n
#include "../coverage-checks.h"
// ζ m9 (#88, #314): constructor templates ([temp.mem]/1, [class.ctor]): chosen by deduction as
// other constructors are; never a copy constructor ([class.copy.ctor]/5), so a copy uses the
// implicit one. The iterator-pair form every container has.
// EXIT: 0
struct S {
  int v;
  template<class T> S(T t) : v(int(t) * 2) {}
  S() : v(1) {}
};
template<class U> struct V {
  U n;
  template<class It> V(It first, It last) : n(U(last - first)) {}
};
using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  S a(3);
  S b;
  S c(a);
  int arr[5];
  V<long> v(arr, arr + 5);
  checks.check("a-v", bool(a.v == 6));
  checks.check("b-v", bool(b.v == 1));
  checks.check("c-v", bool(c.v == 6));
  checks.check("v-n", bool(v.n == 5));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
