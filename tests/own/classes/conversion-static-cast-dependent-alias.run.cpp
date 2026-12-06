// CHECKS: static-cast-first static-cast-second
#include "../coverage-checks.h"
// [expr.static.cast], [over.match.conv], [class.conv.fct]
template<class T> using Result = T;

template<class T> struct Number {
  T value;
  operator Result<T>() const { return value; }
};

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  const Number<int> first{7};
  const Number<long> second{11};
  checks.fail_if("static-cast-first", bool(static_cast<int>(first) != 7));
  checks.fail_if("static-cast-second", bool(static_cast<long>(second) != 11));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
