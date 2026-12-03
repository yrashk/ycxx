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

int main() {
  int x = 4;
  if (choose({&x, 3}) != 7) return 1;
  if (pointer_or_fraction({&x, 5}) != 5) return 2;
  if (text({"hi", 6}) != 6) return 3;
  if (tagged({green, 7}) != 7) return 4;
  if (nested({{1, 2}, 3}) != 5) return 5;
  if (named({"abc", 4}) != 7) return 6;
  if (by_reference({&x, 8}) != 8) return 7;
  if (null({nullptr}) != 1) return 8;
  return 0;
}
