// CHECKS: closure-object-call copy-constructed-closure copied-closure-state
#include "../coverage-checks.h"
// θ step 2 (#280), spec-only: a closure type without a lambda-capture has a defaulted default constructor
// and copy assignment; closure objects are copied with their captured state
// ([expr.prim.lambda.closure]).
using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  auto plain = [](int x) { return x + 1; };
  decltype(plain) other;
  checks.fail_if("closure-object-call", (other(1) != 2) ? true : false);
  other = plain;
  int k = 4;
  auto cap = [k] { return k; };
  auto copy = cap;
  k = 40;
  checks.fail_if("copy-constructed-closure", (copy() != 4) ? true : false);
  auto c = [n = 1]() mutable { return n++; };
  c();
  auto d = c;
  checks.fail_if("copied-closure-state", (c() != 2 || d() != 2) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
