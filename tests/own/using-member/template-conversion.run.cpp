// CHECKS: a-value i-value
#include "../coverage-checks.h"
// Using-declarations of conversion functions in class templates, from a nondependent base and
// from a dependent one ([namespace.udecl]/1, [class.conv.fct], [temp.dep.type]). (#1150)
struct B {
  explicit operator bool() const { return true; }
};
struct Ints {
  operator bool() const { return true; }
};
struct Chars {
  operator bool() const { return false; }
};
template <class T> struct N : B {
  using B::operator bool;
};
template <class Fn> struct D : Fn {
  using Fn::operator bool;
};
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  N<int> a;
  D<Ints> i;
  D<Chars> c;
  int bad = 0;
  if (checks.fail_if("a-value", bool(!a || !static_cast<bool>(N<long>{})))) bad |= 1;
  if (checks.fail_if("i-value", bool(!i || c))) bad |= 2;
  return bad;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
