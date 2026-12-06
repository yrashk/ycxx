// CHECKS: inline-first-call inline-second-call initialize-once function-pointer-identity
// CHECKS: shared-storage member-first-call member-second-call member-initialize-once
#include "../coverage-checks.h"
// ι (#291): a static block variable in an inline function, or in a member function defined in
// its class (implicitly inline, [class.mfct]/1), is one variable, initialized once like any
// other ([dcl.inline], [stmt.dcl]/3).
// EXIT: 0
int inits = 0;

int make() {
  ++inits;
  return 1;
}

inline int bump() {
  static int n = make();
  return n++;
}

inline int* storage() {
  static int s = 9;
  return &s;
}

struct S {
  int get() {
    static int g = make() * 30;
    return g++;
  }
};

using Coverage = ycxx_test::Checks<8>;

int exercise(Coverage& checks) {
  if (checks.fail_if("inline-first-call", bump() != 1))
    return 1;
  if (checks.fail_if("inline-second-call", bump() != 2))
    return 2;
  if (checks.fail_if("initialize-once", inits != 1))
    return 3;
  int* (*fp)() = storage;
  if (checks.fail_if("function-pointer-identity", fp() != storage()))
    return 4;
  *fp() = 11;
  if (checks.fail_if("shared-storage", *storage() != 11))
    return 5;
  S s;
  if (checks.fail_if("member-first-call", s.get() != 30))
    return 6;
  if (checks.fail_if("member-second-call", S().get() != 31))
    return 7;
  if (checks.fail_if("member-initialize-once", inits != 2))
    return 8;
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status;
}
