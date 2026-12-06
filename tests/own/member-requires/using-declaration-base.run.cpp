// CHECKS: big-get big-other small-other-10 small-other-5
#include "../coverage-checks.h"
// #1417 [namespace.udecl], [over.match.funcs.general], [over.match.viable]: a derived member
// with a trailing requires-clause does not correspond to the unconstrained base member a
// using-declaration names, so it does not hide it; when the derived constraint is not
// satisfied, the derived member is not viable and the base member is called.
template<class T> concept Small = sizeof(T) <= 2;

struct Base {
  int get() const { return 1; }
  int other(int x) const { return x; }
};

template<class T>
struct Derived : Base {
  using Base::get;
  using Base::other;
  int get() const requires Small<T> { return 2; }
  int other(long x) const requires Small<T> { return int(x) * 2; }
};

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  Derived<int> big;
  checks.fail_if("big-get", (big.get() != 1) ? true : false);
  checks.fail_if("big-other", (big.other(5L) != 5) ? true : false);   // derived unsatisfied: base other(int) after conversion
  Derived<char> small;
  checks.fail_if("small-other-10", (small.other(5L) != 10) ? true : false);   // different parameter types: exact match wins
  checks.fail_if("small-other-5", (small.other(5) != 5) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
