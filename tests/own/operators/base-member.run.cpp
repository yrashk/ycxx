// CHECKS: a-value b-value h-value r-value d
#include "../coverage-checks.h"
// #2453: an operator expression's member candidates are what qualified lookup of the operator's
// name finds in the left operand's class, its own members or a base's ([over.match.oper]/3.1,
// [class.member.lookup]), as `in >> a` finds basic_istream's operator>> for an istringstream.
// Fixes #1426 as well.
// EXIT: 0
#include <compare>
struct IS {
  int got = 0;
  IS& operator>>(int& v) { v = 12; ++got; return *this; }
  int operator+(int v) const { return v + 1; }
  int operator<<(int v) const { return v + 2; }
};
struct SS : IS {};
struct SSS : SS { int extra = 0; };

template <class C> struct Ios { int state = 0; };
template <class C> struct IStream : virtual Ios<C> {
  int got = 0;
  IStream& operator>>(int& v) { v = 34; ++got; return *this; }
  IStream& operator>>(IStream& (*pf)(IStream&)) { return pf(*this); }
};
template <class C> struct StringStream : IStream<C> { int extra = 0; };

// A derived member hides the base's ([class.member.lookup]/6).
struct Hiding : IS {
  int operator+(long v) const { return int(v) + 100; }
};
// A non-member candidate still competes with the base's member.
struct Q {
  int operator-(int) const { return 1; }
};
struct R : Q {};
int operator-(const R&, const char*) { return 3; }
// #1426: comparison, compound assignment, rewritten and synthesized comparisons, subscript, call
// and unary operators declared by a base.
struct Ops {
  bool operator==(int v) const { return v == 7; }
  int operator+=(int) { return 30; }
  std::strong_ordering operator<=>(int v) const { return 7 <=> v; }
  int operator[](int i) const { return i * 2; }
  int operator()(int i) const { return i + 1; }
  int operator-() const { return -5; }
};
struct DerivedOps : Ops {};

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  SSS in;
  int a = 0;
  in >> a;
  checks.fail_if("a-value", (a != 12 || in.got != 1 || in + 1 != 2 || (in << 1) != 3) ? true : false);
  StringStream<char> s;
  int b = 0;
  s >> b;
  checks.fail_if("b-value", (b != 34 || s.got != 1) ? true : false);
  Hiding h;
  checks.fail_if("h-value", (h + 1 != 101) ? true : false);
  R r;
  checks.fail_if("r-value", (r - 1 != 1 || r - "c" != 3) ? true : false);
  DerivedOps d;
  checks.fail_if("d", (!(d == 7 && d != 8 && (d += 1) == 30 && d < 9 && (d <=> 7) == 0 && d[3] == 6 && d(4) == 5 && -d == -5)) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
