// CHECKS: u-v u-peek-100 live-0 during u-peek-105 live-1
#include "../coverage-checks.h"
// #356: a dependent default argument of class type creates a temporary per call that uses it,
// destroyed at the end of the full-expression containing the call ([class.temporary],
// [dcl.fct.default], [temp.inst]).
// EXIT: 0
int live = 0, made = 0;

struct Tracked {
  int v;
  Tracked(int x) : v(x) { ++live; ++made; }
  Tracked(const Tracked& o) : v(o.v) { ++live; ++made; }
  ~Tracked() { --live; }
};

template<class T>
struct User {
  int peek(const T& t = T(sizeof(T))) { return live * 100 + t.v; }
  User(const T& t = T(7)) : v(t.v) {}
  int v;
};

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  User<Tracked> u;
  checks.fail_if("u-v", (u.v != 7 || live != 0 || made != 1) ? true : false);
  int s = static_cast<int>(sizeof(Tracked));
  checks.fail_if("u-peek-100", (u.peek() != 100 + s) ? true : false);
  checks.fail_if("live-0", (live != 0 || made != 2) ? true : false);
  int during = (u.peek(), live);
  checks.fail_if("during", (during != 1 || live != 0) ? true : false);
  Tracked mine(5);
  checks.fail_if("u-peek-105", (u.peek(mine) != 105 || made != 4) ? true : false);
  checks.fail_if("live-1", (live != 1) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
