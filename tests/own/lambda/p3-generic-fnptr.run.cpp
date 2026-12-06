// CHECKS: int-function-pointer long-function-pointer deduced-function-pointer
// CHECKS: explicit-char-target constrained-pointer
#include "../coverage-checks.h"
// θ step 3 (#281), spec-only: a captureless generic lambda has a conversion function template to
// pointer to function; the target pointer type deduces the invented template parameters
// ([expr.prim.lambda.closure], [temp.deduct.conv]).
int apply(int (*f)(int), int x) { return f(x); }

using Coverage = ycxx_test::Checks<5>;

int exercise(Coverage& checks) {
  auto inc = [](auto x) { return x + 1; };
  int (*pi)(int) = inc;
  long (*pl)(long) = inc;
  if (checks.fail_if("int-function-pointer", pi(1) != 2))
    return 1;
  if (checks.fail_if("long-function-pointer", pl(40L) != 41L))
    return 2;
  if (checks.fail_if("deduced-function-pointer", apply(inc, 9) != 10))
    return 3;
  auto first = [](auto a, auto) { return a; };
  char (*pc)(char, long) = first;
  if (checks.fail_if("explicit-char-target", pc('k', 5L) != 'k'))
    return 4;
  auto tmpl = []<class T>(T a, T b) { return a - b; };
  int (*pt)(int, int) = tmpl;
  if (checks.fail_if("constrained-pointer", pt(9, 4) != 5))
    return 5;
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status;
}
