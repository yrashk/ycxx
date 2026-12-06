// CHECKS: class-copy-capture class-reference-capture member-mutation local-class-capture
#include "../coverage-checks.h"
// θ step 2 (#280), spec-only: capturing an object of class type with trivial members, by copy (the
// closure gets its own copy) and by reference ([expr.prim.lambda.capture]).
struct Point { int x; int y; };

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  Point p{1, 2};
  auto byCopy = [p] { return p.x * 10 + p.y; };
  auto byRef = [&p] { return p.x * 10 + p.y; };
  p.x = 3;
  checks.fail_if("class-copy-capture", (byCopy() != 12) ? true : false);
  checks.fail_if("class-reference-capture", (byRef() != 32) ? true : false);
  auto move = [&p](int dx) { p.x += dx; };
  move(4);
  checks.fail_if("member-mutation", (p.x != 7) ? true : false);
  auto local = [p]() mutable { p.y = 100; return p.y; };
  checks.fail_if("local-class-capture", (local() != 100 || p.y != 2) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
