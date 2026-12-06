// CHECKS: s-from-x e-from-x f-from-x sy flat-0-x tri-n elided-v-1-x grid-0-1-y
#include "../coverage-checks.h"
// δ s1 (#86): nested braces and brace elision in aggregate initialization, arrays of structs,
// arrays inside structs, a two-dimensional array of structs ([dcl.init.aggr]).
// EXIT: 0
struct Point { int x; int y; };
struct Segment { Point from; Point to; };
struct Poly { int n; Point v[3]; };

using Coverage = ycxx_test::Checks<8>;

static int exercise(Coverage& checks) {
  Segment s = {{1, 2}, {3, 4}};
  checks.fail_if("s-from-x", (s.from.x != 1 || s.from.y != 2 || s.to.x != 3 || s.to.y != 4) ? true : false);
  // brace elision: the inner braces may be left out
  Segment e = {5, 6, 7, 8};
  checks.fail_if("e-from-x", (e.from.x != 5 || e.to.y != 8) ? true : false);
  // a braced inner list with too few elements, then an elided one
  Segment f = {{9}, 10};
  checks.fail_if("f-from-x", (f.from.x != 9 || f.from.y != 0 || f.to.x != 10 || f.to.y != 0) ? true : false);
  Point pts[3] = {{1, 1}, {2, 4}, {3, 9}};
  int sy = 0;
  for (int i = 0; i < 3; i++) sy += pts[i].y;
  checks.fail_if("sy", (sy != 14) ? true : false);
  Point flat[2] = {1, 2, 3};
  checks.fail_if("flat-0-x", (flat[0].x != 1 || flat[0].y != 2 || flat[1].x != 3 || flat[1].y != 0) ? true : false);
  Poly tri = {3, {{0, 0}, {4, 0}, {0, 3}}};
  checks.fail_if("tri-n", (tri.n != 3 || tri.v[1].x != 4 || tri.v[2].y != 3) ? true : false);
  Poly elided = {2, 1, 2, 3, 4};
  checks.fail_if("elided-v-1-x", (elided.v[1].x != 3 || elided.v[1].y != 4 || elided.v[2].x != 0) ? true : false);
  Point grid[2][2] = {{{1, 2}, {3, 4}}, {{5, 6}}};
  checks.fail_if("grid-0-1-y", (grid[0][1].y != 4 || grid[1][0].x != 5 || grid[1][1].x != 0) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
