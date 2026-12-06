// CHECKS: x-value y-value f-result c-b m-result global
#include "../coverage-checks.h"
// δ s4 (#86), from the enumerations' review: values beyond int choose a wider underlying type
// ([dcl.enum]/7), unsigned int where it holds them; a fixed underlying type is the better
// promotion ([conv.prom]/4, [over.ics.rank]); inside the list an enumerator has its value's type
// ([dcl.enum]/5); a nested enumeration as a parameter type; an enumeration variable at namespace
// scope.
// EXIT: 0
enum Big { b0 = 0x100000000LL };
enum U { u0 = 0x80000000u };
enum E : short { e1 = 1 };
enum class C { a = 1, b = a + 1 };
struct S { enum Mode { x, y }; };
enum G { g3 = 3 };
G global = g3;
int f(short) { return 0; }
int f(int) { return 1; }
int m(S::Mode v) { return v; }
using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  long long x = b0;
  checks.fail_if("x-value", (x != 0x100000000LL) ? true : false);
  long long y = -u0;
  checks.fail_if("y-value", (y != 0x80000000LL) ? true : false);
  checks.fail_if("f-result", (f(e1) != 0) ? true : false);
  checks.fail_if("c-b", (C::b == C::a) ? true : false);
  checks.fail_if("m-result", (m(S::y) != 1) ? true : false);
  checks.fail_if("global", (global != g3) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
