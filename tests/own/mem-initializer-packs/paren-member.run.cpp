// CHECKS: box-value-moved target around-m-a doubled-m-a scalar-value boxed-value
#include "../coverage-checks.h"
// #1400: pack expansions in a member's parenthesized mem-initializer expression-list
// ([class.base.init], [temp.variadic]): a forwarding constructor template keeping value
// categories, an expansion beside other arguments, a pattern that is a larger expression, and a
// scalar member initialized from a one-element pack.
// EXIT: 0
struct MoveOnly {
  int v;
  MoveOnly(int x) : v(x) {}
  MoveOnly(MoveOnly&& o) : v(o.v) { o.v = 0; }
  MoveOnly(const MoveOnly&) = delete;
};
struct Holder {
  int moved;
  int& ref;
  Holder(MoveOnly m, int& r) : moved(m.v), ref(r) {}
};
template<class T> struct Box {
  T value;
  template<class... A> Box(A&&... args) : value(static_cast<A&&>(args)...) {}
};

struct Three { int a, b, c, d; Three(int w, int x, int y, int z) : a(w), b(x), c(y), d(z) {} };
template<class... A> struct Around {
  Three m;
  Around(A... args) : m(1, args..., 2) {}
};
template<class... A> struct Doubled {
  Three m;
  Doubled(A... args) : m((args * 2)...) {}
};
template<class... A> struct Scalar {
  long value;
  Scalar(A... args) : value(args...) {}
};

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  int target = 5;
  MoveOnly source(40);
  Box<Holder> box(static_cast<MoveOnly&&>(source), target);
  checks.fail_if("box-value-moved", (box.value.moved != 40 || source.v != 0) ? true : false);
  box.value.ref = 9;
  checks.fail_if("target", (target != 9) ? true : false);

  Around<int, int> around(7, 8);
  checks.fail_if("around-m-a", (around.m.a != 1 || around.m.b != 7 || around.m.c != 8 || around.m.d != 2) ? true : false);

  Doubled<int, int, int, int> doubled(1, 2, 3, 4);
  checks.fail_if("doubled-m-a", (doubled.m.a != 2 || doubled.m.b != 4 || doubled.m.c != 6 || doubled.m.d != 8) ? true : false);

  Scalar<int> scalar(42);
  checks.fail_if("scalar-value", (scalar.value != 42) ? true : false);
  Box<int> boxed(11);
  checks.fail_if("boxed-value", (boxed.value != 11) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
