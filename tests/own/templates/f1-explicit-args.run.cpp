// CHECKS: convert-a convert-true convert-98-l larger-5-l larger-97 larger-b scaled-21 scaled-10-l
// CHECKS: scaled-4 g-result-1 g-result-2 g-result-2-2 g-result-2-3
#include "../coverage-checks.h"
// ζ f1 (#88): explicitly specified template arguments: all of them, or a prefix with the rest
// deduced; an explicit argument fixes a parameter type, so the call converts arguments that
// deduction alone would reject as conflicting; an empty list `f<>` still deduces but considers
// only templates ([temp.arg.explicit], [temp.deduct.call], [over.match.best]).
// EXIT: 0
template<class R, class T>
R convert(T x) { return x; }

template<class T>
T larger(T a, T b) {
  if (a < b) return b;
  return a;
}

template<int N, class T>
T scaled(T x) { return x * N; }

int g(int) { return 1; }
template<class T>
int g(T) { return 2; }

using Coverage = ycxx_test::Checks<13>;

static int exercise(Coverage& checks) {
  checks.fail_if("convert-a", (convert<char>(321) != 'A') ? true : false);
  checks.fail_if("convert-true", (convert<bool>(7) != true) ? true : false);
  checks.fail_if("convert-98-l", (convert<long, char>('b') != 98L) ? true : false);
  checks.fail_if("larger-5-l", (larger<long>(3, 5L) != 5L) ? true : false);
  checks.fail_if("larger-97", (larger<int>('a', 1) != 97) ? true : false);
  checks.fail_if("larger-b", (larger<char>(66, 'A') != 'B') ? true : false);
  checks.fail_if("scaled-21", (scaled<3>(7) != 21) ? true : false);
  checks.fail_if("scaled-10-l", (scaled<2, long>(5) != 10L) ? true : false);
  checks.fail_if("scaled-4", (scaled<4, char>(true) != 4) ? true : false);
  checks.fail_if("g-result-1", (g(1) != 1) ? true : false);
  checks.fail_if("g-result-2", (g<>(1) != 2) ? true : false);
  checks.fail_if("g-result-2-2", (g<int>(1) != 2) ? true : false);
  checks.fail_if("g-result-2-3", (g<long>('c') != 2) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
