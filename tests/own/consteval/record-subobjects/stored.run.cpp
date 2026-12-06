// CHECKS: base-x tagged-x braced-value
#include "../../coverage-checks.h"
// [expr.const], [dcl.init.aggr], [class.base.init], [dcl.init.ref]: constants of classes with
// bases, class and array members and reference members, computed by constant evaluation and
// read at run time (#1140, #2033).
// EXIT: 0
struct Base { int x; };
struct Pair { int a, b; };
struct Level1 : Base { Pair pairs[2]; };
struct Level2 : Level1 { int z; };
constexpr Level2 make_levels() {
  Level2 v{{{1}, {{2, 3}, {4, 5}}}, 6};
  Pair p = v.pairs[1];
  v.pairs[0] = p;
  v.x += p.a;
  return v;
}
constexpr Level2 levels = make_levels();
static_assert(levels.x == 5 && levels.pairs[0].b == 5 && levels.z == 6);

struct Point {
  int x, y;
  constexpr Point(int a, int b) : x(a), y(b) {}
};
struct Tagged : Point {
  Pair pair;
  constexpr Tagged(Pair p) : Point(p.a, p.b), pair(p) {}
};
constexpr Tagged tagged{Pair{7, 8}};
static_assert(tagged.y == 8 && tagged.pair.a == 7);

constexpr int answer = 42;
struct Ref { const int& value; int x; };
constexpr Ref braced{answer, 3};
constexpr Ref make_ref() { return Ref{answer, 4}; }
constexpr Ref returned = make_ref();
static_assert(&braced.value == &answer && returned.x == 4);

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  const Base& base = levels;
  checks.fail_if("base-x", (base.x != 5 || levels.pairs[0].a != 4 || levels.pairs[1].b != 5 || levels.z != 6) ? true : false);
  checks.fail_if("tagged-x", (tagged.x != 7 || tagged.y != 8 || tagged.pair.b != 8) ? true : false);
  checks.fail_if("braced-value", (&braced.value != &answer || braced.value + braced.x != 45 || &returned.value != &answer) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
