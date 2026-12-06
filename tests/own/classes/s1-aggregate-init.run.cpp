// CHECKS: copy-list direct-list omitted-members empty-list value-initialization member-defaults
// CHECKS: partial-array zero-initialized-array aggregate-reference explicit-array-bound
#include "../coverage-checks.h"
// δ s1 (#86): aggregate initialization with `= {…}` and `{…}`, fewer initializers than members
// (the rest copy-initialized from an empty initializer list, i.e. zero), `{}` and `= {}`, local
// array aggregate initialization ([dcl.init.aggr], [dcl.init.list], [dcl.init.general]).
// EXIT: 0
struct Triple {
  int a;
  long b;
  char c;
};

using Coverage = ycxx_test::Checks<10>;

int exercise(Coverage& checks) {
  Triple t = {1, 2, 'x'};
  checks.check("copy-list", !(t.a != 1 || t.b != 2 || t.c != 'x'));
  Triple u{4, 5, 'y'};
  checks.check("direct-list", !(u.a != 4 || u.b != 5 || u.c != 'y'));
  Triple v = {7};
  checks.check("omitted-members", !(v.a != 7 || v.b != 0 || v.c != 0));
  Triple w{};
  checks.check("empty-list", !(w.a != 0 || w.b != 0 || w.c != 0));
  Triple z = {};
  checks.check("value-initialization", !(z.a != 0 || z.b != 0 || z.c != 0));
  Triple e{8, 9};
  checks.check("member-defaults", !(e.a != 8 || e.b != 9 || e.c != 0));
  int arr[3] = {1, 2};
  checks.check("partial-array", !(arr[0] != 1 || arr[1] != 2 || arr[2] != 0));
  int zero[4] = {};
  checks.check("zero-initialized-array", !(zero[0] != 0 || zero[3] != 0));
  int n = 3;
  long m = n + 1;
  Triple r = {n * 2, m, 'b'};
  checks.check("aggregate-reference", !(r.a != 6 || r.b != 4 || r.c != 'b'));
  int sized[] = {5, 6, 7};
  checks.check("explicit-array-bound", !(sized[2] != 7));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
