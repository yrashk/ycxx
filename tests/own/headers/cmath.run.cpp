// CHECKS: int-float int-double int-30
#include "../coverage-checks.h"
// [c.math], [cmath.syn]: <cmath>'s functions for float, double and long double, through libycxx
// and the C library (#1625, #1722, #2117). Each result is exact or correctly rounded.
// PARITY: #349 x86-64 Linux compiles glibc's <math.h> since #1625, #1722 and #2117
#include <cmath>

template <class T> int check(int base) {
  const T two = 2, x = T(6.5);
  if (std::sqrt(T(4)) != 2 || std::sqrt(T(2)) * std::sqrt(T(2)) - two > T(1e-6)) return base + 1;
  if (std::sin(T(0)) != 0 || std::fabs(std::sin(T(3.14159265358979323846L)) ) > T(1e-6)) return base + 2;
  if (std::pow(two, T(10)) != 1024 || std::pow(T(0.5), T(3)) != T(0.125)) return base + 3;
  if (std::fmod(T(7.5), two) != T(1.5) || std::fmod(T(-7.5), two) != T(-1.5)) return base + 4;
  int e = 0;
  if (std::frexp(x, &e) != T(0.8125) || e != 3) return base + 5;
  if (std::lround(x) != 7 || std::lround(-x) != -7 || std::lround(T(2.4)) != 2) return base + 6;
  if (!std::isnan(std::sqrt(T(-1))) || std::isnan(x) || !std::isnan(T(NAN))) return base + 7;
  if (!std::isinf(T(INFINITY)) || std::fpclassify(T(0)) != FP_ZERO || !std::isless(T(1), two)) return base + 8;
  return 0;
}

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  if (int r = check<float>(10)) {
    checks.check("int-float", false);
    return r;
  }
  checks.check("int-float", true);
  if (int r = check<double>(20)) {
    checks.check("int-double", false);
    return r;
  }
  checks.check("int-double", true);
  if (int r = check<long double>(30)) {
    checks.check("int-30", false);
    return r;
  }
  checks.check("int-30", true);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
