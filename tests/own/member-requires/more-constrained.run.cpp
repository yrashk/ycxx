// CHECKS: d-which u-which i-which
#include "../coverage-checks.h"
// #1417 [over.match.best.general], [temp.constr.order]: of two satisfied non-template member
// functions with the same parameter types, the one whose constraints subsume the other's is
// better; an unconstrained one is the least constrained of all.
template<class T> inline constexpr bool integral = false;
template<> inline constexpr bool integral<int> = true;
template<> inline constexpr bool integral<unsigned> = true;
template<class T> concept Integral = integral<T>;
template<class T> concept SignedIntegral = Integral<T> && (T(-1) < T(0));

template<class T>
struct Classify {
  int which() { return 1; }
  int which() requires Integral<T> { return 2; }
  int which() requires SignedIntegral<T> { return 3; }
};

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  Classify<double> d;
  Classify<unsigned> u;
  Classify<int> i;
  checks.fail_if("d-which", (d.which() != 1) ? true : false);
  checks.fail_if("u-which", (u.which() != 2) ? true : false);
  checks.fail_if("i-which", (i.which() != 3) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
