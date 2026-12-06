// CHECKS: body init m-value-a
#include "../coverage-checks.h"
// #1400: an expansion nested in another operand, `h(g(args...))`, in a function body and in a
// mem-initializer ([temp.variadic]): the inner expansion takes `args`, so the enclosing operand
// names no pack. An instantiation reported `args` as used without '...'.
// EXIT: 0
int g(int a, int b) { return a * 10 + b; }
int h(int a) { return a + 1; }
struct Body { int v; template<class... A> Body(A... args) { v = h(g(args...)); } };
struct Init { int v; template<class... A> Init(A... args) : v(h(g(static_cast<A&&>(args)...))) {} };
template<class T> struct Member {
  T value;
  template<class... A> Member(int, A... args) : value(h(g(args...)), g(args...)) {}
};
struct Pair { int a, b; Pair(int x, int y) : a(x), b(y) {} };
using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  checks.fail_if("body", (Body(1, 2).v != 13) ? true : false);
  checks.fail_if("init", (Init(3, 4).v != 35) ? true : false);
  Member<Pair> m(0, 5, 6);
  checks.fail_if("m-value-a", (m.value.a != 57 || m.value.b != 56) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
