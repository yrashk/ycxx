// CHECKS: h-call h-f g-call m-call
#include "../coverage-checks.h"
// θ step 2 (#280), spec-only: a closure object stored in a member of a class template specialized on the
// closure type, and called through it ([expr.prim.lambda.closure], [temp.arg.type], [dcl.init.aggr]).
template<class F> struct Holder {
  F f;
  int call(int x) { return f(x); }
};

template<class F> Holder<F> hold(F f) { return Holder<F>{f}; }

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  int k = 3;
  auto l = [k](int x) { return x * k; };
  Holder<decltype(l)> h{l};
  checks.fail_if("h-call", (h.call(5) != 15) ? true : false);
  checks.fail_if("h-f", (h.f(2) != 6) ? true : false);
  auto g = hold([&k](int x) { return x + k; });
  k = 30;
  checks.fail_if("g-call", (g.call(1) != 31) ? true : false);
  auto m = hold([n = 0](int x) mutable { n += x; return n; });
  m.call(2);
  checks.fail_if("m-call", (m.call(3) != 5) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
