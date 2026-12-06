// CHECKS: choose pointer-or-fraction text tagged nested named by-reference null-nonnull
#include "../coverage-checks.h"
// [over.ics.list]/8, [dcl.init.aggr]: a braced argument converts to an aggregate whose members it
// can initialize, pointers, enumerations, nested aggregates and classes with constructors among
// them, by a user-defined conversion sequence (#231).
#include <string>

enum Color { red, green };
struct Pointer { int* p; int n; };
struct Text { const char* s; int n; };
struct Tagged { Color c; int n; };
struct Inner { int a, b; };
struct Outer { Inner in; int c; };
struct Named { std::string s; int n; };
struct Fraction { double d; };

int choose(Pointer p) { return *p.p + p.n; }
int choose(long) { return -1; }
int pointer_or_fraction(Pointer p) { return p.n; }
int pointer_or_fraction(Fraction) { return -1; }
int text(Text t) { return t.s[0] == 'h' ? t.n : -1; }
int text(int) { return -1; }
int tagged(Tagged t) { return t.c == green ? t.n : -1; }
int tagged(long) { return -1; }
int nested(Outer o) { return o.in.b + o.c; }
int nested(long) { return -1; }
int named(Named n) { return int(n.s.size()) + n.n; }
int named(long) { return -1; }
int by_reference(const Pointer& p) { return p.n; }
int by_reference(long) { return -1; }
int null(int* p) { return p ? -1 : 1; }
int null(Fraction) { return -1; }

using Coverage = ycxx_test::Checks<8>;

static int exercise(Coverage& checks) {
  int x = 4;
  checks.fail_if("choose", (choose({&x, 3}) != 7) ? true : false);
  checks.fail_if("pointer-or-fraction", (pointer_or_fraction({&x, 5}) != 5) ? true : false);
  checks.fail_if("text", (text({"hi", 6}) != 6) ? true : false);
  checks.fail_if("tagged", (tagged({green, 7}) != 7) ? true : false);
  checks.fail_if("nested", (nested({{1, 2}, 3}) != 5) ? true : false);
  checks.fail_if("named", (named({"abc", 4}) != 7) ? true : false);
  checks.fail_if("by-reference", (by_reference({&x, 8}) != 8) ? true : false);
  checks.fail_if("null-nonnull", (null({nullptr}) != 1) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
