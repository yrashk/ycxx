// CHECKS: b-v c-v b-outer b-inner-2 b-inner-static-cast b-both c-both box-static-cast box-5
// CHECKS: c-later-3 c-later-4
#include "../coverage-checks.h"
// #356: member function templates of a class template whose default arguments depend on the
// class template's parameter, on the member template's own parameter, or on both: a member
// function, a constructor template, a static member function template, explicit template
// arguments, and a default naming a later member ([temp.mem], [class.mem.general],
// [dcl.fct.default], [temp.inst]).
// EXIT: 0
template<class T>
struct Box {
  int v;
  template<class U> Box(U, int x = sizeof(T) * 10 + sizeof(U)) : v(x) {}
  template<class U> int outer(int x = sizeof(T)) { return x + static_cast<int>(sizeof(U)) * 100; }
  template<class U> int inner(int x = sizeof(U)) { return x; }
  template<class U> int both(int x = sizeof(T) * 10 + sizeof(U)) { return x; }
  template<class U> static int s(int x = sizeof(T) + sizeof(U) + extra()) { return x; }
  template<class U> T later(T t = T(scale) * T(sizeof(U))) { return t; }

  static int extra() { return 1000; }
  static constexpr int scale = 3;
};

using Coverage = ycxx_test::Checks<11>;

static int exercise(Coverage& checks) {
  Box<char> b(0);
  checks.fail_if("b-v", (b.v != 10 + static_cast<int>(sizeof(int))) ? true : false);
  Box<int> c('x', 7);
  checks.fail_if("c-v", (c.v != 7) ? true : false);
  checks.fail_if("b-outer", (b.outer<short>() != 1 + 100 * static_cast<int>(sizeof(short))) ? true : false);
  checks.fail_if("b-inner-2", (b.inner<char>(2) != 2) ? true : false);
  checks.fail_if("b-inner-static-cast", (b.inner<long>() != static_cast<int>(sizeof(long))) ? true : false);
  checks.fail_if("b-both", (b.both<char>() != 11) ? true : false);
  checks.fail_if("c-both", (c.both<char>() != 10 * static_cast<int>(sizeof(int)) + 1) ? true : false);
  checks.fail_if("box-static-cast", (Box<short>::s<char>() != static_cast<int>(sizeof(short)) + 1001) ? true : false);
  checks.fail_if("box-5", (Box<long>::s<int>(5) != 5) ? true : false);
  checks.fail_if("c-later-3", (c.later<short>() != 3 * static_cast<int>(sizeof(short))) ? true : false);
  checks.fail_if("c-later-4", (c.later<char>(4) != 4) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
