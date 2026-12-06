// CHECKS: d-5 e
#include "../coverage-checks.h"
// A using-declared `operator[]` in a subscript expression, and a further-derived class's
// operator expressions finding the base's using-declared operators ([namespace.udecl]/1,
// [over.match.oper], [over.sub], [class.member.lookup]). (#1150)
struct B {
  bool operator==(int v) const { return v == 7; }
  int operator[](int i) const { return 100 + i; }
};
struct D : B {
  using B::operator==;
  bool operator==(const char*) const { return true; }
  using B::operator[];
};
struct E : D {};
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  D d;
  E e;
  int bad = 0;
  if (checks.fail_if("d-5", bool(d[5] != 105))) bad |= 1;
  if (checks.fail_if("e", bool(!(e == 7) || e[1] != 101))) bad |= 2;
  return bad;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
