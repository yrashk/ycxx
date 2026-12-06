// CHECKS: static-cast-long-2 static-cast-int-1 int-short int-int fl static-cast-f
// CHECKS: static-cast-int-1-2 static-cast-long-f
#include "../coverage-checks.h"
// ι (#313): an explicit type conversion to a pointer or reference to function is the target of
// an overload set: `static_cast`, a C-style cast and a functional cast through an alias
// ([over.over], [expr.static.cast], [expr.cast], [expr.type.conv]).
// EXIT: 0
int f(int) { return 1; }
int f(long) { return 2; }
int f(short) { return 3; }

using fl = int (*)(long);
using rs = int (&)(short);

using Coverage = ycxx_test::Checks<8>;

static int exercise(Coverage& checks) {
  checks.fail_if("static-cast-long-2", (static_cast<int (*)(long)>(f)(0) != 2) ? true : false);
  checks.fail_if("static-cast-int-1", (static_cast<int (*)(int)>(&f)(0) != 1) ? true : false);
  checks.fail_if("int-short", (((int (*)(short))f)(0) != 3) ? true : false);
  checks.fail_if("int-int", (((int (*)(int))&f)(0) != 1) ? true : false);
  checks.fail_if("fl", (fl(f)(0) != 2) ? true : false);
  checks.fail_if("static-cast-f", (static_cast<rs>(f)(0) != 3) ? true : false);
  checks.fail_if("static-cast-int-1-2", (static_cast<int (&)(int)>(f)(0) != 1) ? true : false);
  // The cast picks a different member than an ordinary call with the same argument would.
  checks.fail_if("static-cast-long-f", (static_cast<int (*)(long)>(f)(1) == f(1)) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
