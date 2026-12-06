// CHECKS: u-mark zeroed-mark
#include "../coverage-checks.h"
// #1417 [special], [class.prop], [temp.constr.order], [over.match.best.general]: when two
// default constructors are both satisfied, the less constrained one is not eligible; the more
// constrained `= default` one is selected and makes the class trivially default constructible.
template<class T> concept Small = sizeof(T) <= 4;
template<class T> concept SmallSigned = Small<T> && (T(-1) < T(0));

template<class T>
struct D {
  T v;
  int mark;
  D() requires Small<T> : v(), mark(1) {}
  D() requires SmallSigned<T> = default;
};


D<int> zeroed;   // static storage: zero-initialized; the trivial constructor leaves mark at 0

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  D<unsigned> u;
  checks.fail_if("u-mark", (u.mark != 1 || u.v != 0) ? true : false);
  checks.fail_if("zeroed-mark", (zeroed.mark != 0) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
