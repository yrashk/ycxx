// CHECKS: written failed std-cout
#include "../coverage-checks.h"
// #1891: a stream tests as bool through `explicit operator bool`, which basic_ostream inherits
// from its virtual base basic_ios ([class.conv.fct]/9, [conv.general]/4).
// STDOUT: 1
#include <iostream>
bool written(std::ostream& o) {
  if (o << 1 << '\n') return true;
  return false;
}
bool failed(std::ostream& o) { return !o; }
using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) { checks.check("written", bool(written(std::cout)));
  checks.check("failed", bool(!failed(std::cout)));
  checks.check("std-cout", bool(std::cout));
  return 0; }

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
