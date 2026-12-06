// CHECKS: p-v q-v p-f-1 p-f-static-cast p-f-2 p-g-6 p-g-15-l plain-s p-s p-deduced
#include "../coverage-checks.h"
// #356: member function templates of an ordinary class whose default arguments depend on the
// member template's own parameter: a member function, a constructor template, a static member
// function template and an explicit template argument ([temp.mem], [dcl.fct.default],
// [temp.inst]). Defaults naming later members are in member-template-later-member.run.cpp.
// EXIT: 0
struct Plain {
  static constexpr int bias = 30;
  static constexpr int later = 5;
  int v;
  template<class U> Plain(U, int x = sizeof(U) + bias) : v(x) {}
  template<class U> int f(int x = sizeof(U)) { return x; }
  template<class U> U g(U u, U d = U(later)) { return u + d; }
  template<class U> static int s(int x = sizeof(U) * 2) { return x; }
  template<class U> int deduced(U u, int x = sizeof(u) + 100) { return x; }
};

using Coverage = ycxx_test::Checks<10>;

static int exercise(Coverage& checks) {
  Plain p('c');
  checks.fail_if("p-v", (p.v != 31) ? true : false);
  Plain q(0L, 4);
  checks.fail_if("q-v", (q.v != 4) ? true : false);
  checks.fail_if("p-f-1", (p.f<char>() != 1) ? true : false);
  checks.fail_if("p-f-static-cast", (p.f<int>() != static_cast<int>(sizeof(int))) ? true : false);
  checks.fail_if("p-f-2", (p.f<char>(2) != 2) ? true : false);
  checks.fail_if("p-g-6", (p.g(1) != 6 || p.g(1, 2) != 3) ? true : false);
  checks.fail_if("p-g-15-l", (p.g<long>(10) != 15L) ? true : false);
  checks.fail_if("plain-s", (Plain::s<short>() != 2 * static_cast<int>(sizeof(short))) ? true : false);
  checks.fail_if("p-s", (p.s<char>(9) != 9) ? true : false);
  checks.fail_if("p-deduced", (p.deduced(1.0) != 100 + static_cast<int>(sizeof(double))) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
