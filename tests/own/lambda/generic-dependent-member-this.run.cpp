// CHECKS: class template-class nested static-template
#include "../coverage-checks.h"
// #3742: in a generic lambda with a capture-default, an unqualified call of a non-static member
// function template with dependent template arguments, `construct<i>(x)`, is `(*this).construct<i>(x)`
// ([class.mfct.non.static]/2), so the lambda captures `this` where it is defined
// ([expr.prim.lambda.capture]/8). libycxx's `std::variant` copy constructor does this.
// EXIT: 0
#include <type_traits>

template <class F> void dispatch(F&& f) { f(std::integral_constant<unsigned long, 2>{}); }

struct V {
  int got = 0;
  template <unsigned long I> void construct(int x) { got = int(I) * 10 + x; }
  template <unsigned long I> static int twice() { return int(I) * 2; }
  void by_reference(int x) { dispatch([&](auto i) { construct<i>(x); }); }
  void nested(int x) {
    [&] { dispatch([&](auto i) { construct<i>(x + 20); }); }();
  }
  int static_call() { int r = 0; dispatch([&](auto i) { r = twice<i>(); }); return r; }
};

template <class T> struct W {
  T got{};
  template <unsigned long I> void construct(T x) { got = T(I) + x; }
  void from(T x) { dispatch([&](auto i) { construct<i>(x); }); }
};

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  V v;
  v.by_reference(3);
  checks.fail_if("class", v.got != 23);
  W<long> w;
  w.from(5);
  checks.fail_if("template-class", w.got != 7);
  v.nested(1);
  checks.fail_if("nested", v.got != 41);
  checks.fail_if("static-template", v.static_call() != 4);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
