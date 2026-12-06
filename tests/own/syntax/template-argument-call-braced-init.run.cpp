// CHECKS: a-x make
#include "../coverage-checks.h"
// [dcl.decl], [dcl.init.list], [temp.names]: a call in a template argument list of a variable's
// type is no parameter list, so its braced initializer is no function body (#1886). Before, the
// item splitter made `Arr<get()> s{};` a function and code generation crashed.
// EXIT: 0
template <int N> struct Arr {
  int x = N;
  constexpr int size() const { return N; }
};
constexpr int get() { return 6; }
struct Q {
  constexpr int get() const { return 6; }
  static constexpr int sget() { return 6; }
};
constexpr Q q;

Arr<get()> a{};
Arr<q.get()> b{};
Arr<Q::sget()> c{}, d{};
Arr<(get())> e{4};
Arr<get()> make() { return {}; }
Arr<get()> pass(Arr<get()> v) { return v; }

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  checks.fail_if("a-x", (a.x != 6 || b.size() != 6 || c.x + d.x != 12 || e.x != 4) ? true : false);
  checks.fail_if("make", (make().x != 6 || pass(a).x != 6) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
