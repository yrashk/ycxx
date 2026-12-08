// CHECKS: a-which b-which
#include "../coverage-checks.h"
// The target is chosen by overload resolution in each specialization ([class.base.init]/6,
// [over.match.ctor]): `S<int>` and `S<long>` delegate to different constructors. #1139.
template <class T>
struct S {
    int which;
    S(int, int) : which(1) {}
    S(long, int) : which(2) {}
    S(T x) : S(x, 0) {}
};

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
    S<int> a(1);
    S<long> b(1L);
    checks.check("a-which", bool(a.which == 1));
    checks.check("b-which", bool(b.which == 2));
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
