// CHECKS: q-x q-y cp-sum pp-sum
#include "../coverage-checks.h"
// θ step 1 (#279), spec-only: `auto` deduces a class type from a prvalue and from an lvalue of class type;
// `auto&` binds to the object ([dcl.type.auto.deduct], [dcl.init]).
template<class A, class B> struct same { static constexpr bool value = false; };
template<class A> struct same<A, A> { static constexpr bool value = true; };

struct P {
  int x, y;
  P(int a, int b) : x(a), y(b) {}
  int sum() const { return x + y; }
};

P make() { return P(1, 2); }

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  auto p = make();
  static_assert(same<decltype(p), P>::value);
  auto q = P(3, 4);
  auto copy = q;
  copy.x = 30;
  checks.fail_if("q-x", (q.x != 3) ? true : false);
  auto& rq = q;
  rq.y = 40;
  checks.fail_if("q-y", (q.y != 40) ? true : false);
  const auto& cp = p;
  static_assert(same<decltype(cp), const P&>::value);
  checks.fail_if("cp-sum", (cp.sum() != 3) ? true : false);
  auto pp = &q;
  static_assert(same<decltype(pp), P*>::value);
  checks.fail_if("pp-sum", (pp->sum() != 43) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
