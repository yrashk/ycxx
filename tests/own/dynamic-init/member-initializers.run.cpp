// CHECKS: scale defaults-a scaled-v braced-a
#include "../coverage-checks.h"
// ι (#94), spec-only: a namespace-scope object of a class with no user-provided constructor but a
// default member initializer that calls an ordinary function is dynamically initialized, and so is
// an object whose constructor reads an earlier namespace-scope variable; both happen before main,
// in definition order ([basic.start.dynamic], [class.base.init], [dcl.init.general]).
// STDOUT: 123M
// EXIT: 0
extern "C" int putchar(int);

int count;

int next() {
  ++count;
  putchar('0' + count);
  return count;
}

struct Defaults {
  int a = next();
  int b = 7;
  int c = a * 10;
};

int scale = next() * 100;

struct Scaled {
  int v;
  Scaled(int x) : v(x * scale) {}
};

Defaults defaults;
Scaled scaled(3);
Defaults braced{};

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  putchar('M');
  putchar('\n');
  checks.fail_if("scale", (scale != 100) ? true : false);
  checks.fail_if("defaults-a", (defaults.a != 2 || defaults.b != 7 || defaults.c != 20) ? true : false);
  checks.fail_if("scaled-v", (scaled.v != 300) ? true : false);
  checks.fail_if("braced-a", (braced.a != 3 || braced.c != 30) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
