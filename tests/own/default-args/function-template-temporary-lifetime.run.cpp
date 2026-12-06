// CHECKS: peek-1010 live-0 during v-value peek-1007 two live-1
#include "../coverage-checks.h"
// #356: a const R& parameter of a function template whose dependent default creates a
// temporary: the temporary lives until the end of the full-expression containing the call,
// then is destroyed, once per use of the default ([class.temporary], [dcl.fct.default],
// [temp.inst]).
// EXIT: 0
int live = 0, made = 0;

struct R {
  int v;
  R(int x) : v(x) { ++live; ++made; }
  R(const R& o) : v(o.v) { ++live; ++made; }
  ~R() { --live; }
};

template<class T>
int peek(const R& r = R(sizeof(T) * 10)) { return live * 1000 + r.v; }

template<class T>
const R& pass(const R& r = R(sizeof(T))) { return r; }

using Coverage = ycxx_test::Checks<7>;

static int exercise(Coverage& checks) {
  checks.fail_if("peek-1010", (peek<char>() != 1010) ? true : false);
  checks.fail_if("live-0", (live != 0 || made != 1) ? true : false);
  int during = (peek<short>(), live);
  checks.fail_if("during", (during != 1 || live != 0 || made != 2) ? true : false);
  int v = pass<int>().v;
  checks.fail_if("v-value", (v != static_cast<int>(sizeof(int)) || live != 0 || made != 3) ? true : false);
  R mine(7);
  checks.fail_if("peek-1007", (peek<char>(mine) != 1007 || made != 4) ? true : false);
  int two = (peek<char>(), peek<short>(), live);
  checks.fail_if("two", (two != 3) ? true : false);
  checks.fail_if("live-1", (live != 1 || made != 6) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
