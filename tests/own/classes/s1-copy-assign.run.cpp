// CHECKS: t-a-1 s-a-1 u-b s-a-10 t-a-3 t-a-0 x-a-10 b2-text-0 arr-0-text-0-z arr-0-text-0-a x-a-5
#include "../coverage-checks.h"
// δ s1 (#86): copy initialization from another struct, struct assignment, assignment from a
// braced list, copies of arrays inside structs, chained assignment ([class.copy.ctor],
// [class.copy.assign], [expr.assign]).
// EXIT: 0
struct Pair { int a; int b; };
struct Buf { int len; char text[4]; };

using Coverage = ycxx_test::Checks<11>;

static int exercise(Coverage& checks) {
  Pair s = {1, 2};
  Pair t = s;
  checks.fail_if("t-a-1", (t.a != 1 || t.b != 2) ? true : false);
  t.a = 10;
  checks.fail_if("s-a-1", (s.a != 1) ? true : false);  // a copy, not an alias
  Pair u{s};
  checks.fail_if("u-b", (u.b != 2) ? true : false);
  s = t;
  checks.fail_if("s-a-10", (s.a != 10 || s.b != 2) ? true : false);
  t = {3, 4};
  checks.fail_if("t-a-3", (t.a != 3 || t.b != 4) ? true : false);
  t = {};
  checks.fail_if("t-a-0", (t.a != 0 || t.b != 0) ? true : false);
  Pair x, y;
  x = y = s;
  checks.fail_if("x-a-10", (x.a != 10 || y.b != 2) ? true : false);

  Buf b1 = {3, {'a', 'b', 'c'}};
  Buf b2 = b1;
  b1.text[0] = 'z';
  checks.fail_if("b2-text-0", (b2.text[0] != 'a' || b2.text[2] != 'c' || b2.text[3] != 0) ? true : false);
  Buf arr[2] = {b1, b2};
  checks.fail_if("arr-0-text-0-z", (arr[0].text[0] != 'z' || arr[1].text[0] != 'a') ? true : false);
  arr[0] = arr[1];
  checks.fail_if("arr-0-text-0-a", (arr[0].text[0] != 'a') ? true : false);
  Pair* p = &x;
  *p = {5, 6};
  checks.fail_if("x-a-5", (x.a != 5 || x.b != 6) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
