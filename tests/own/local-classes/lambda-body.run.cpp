// CHECKS: f-result log g-result-7 g-result-2
#include "../coverage-checks.h"
// Local classes (#117), spec-only: a class defined in a lambda body is a local class of the
// closure's function call operator; it can use the lambda's parameters' types and the captures
// through the lambda body, and is destroyed at the end of the call ([expr.prim.lambda.closure],
// [class.local]).
using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  int log = 0;
  auto f = [&log](int x) {
    struct Step {
      int& out;
      int v;
      int next() const { return v + 1; }
      ~Step() { out += 1000; }
    };
    Step s{log, x};
    return s.next();
  };
  checks.fail_if("f-result", (f(4) != 5) ? true : false);
  checks.fail_if("log", (log != 1000) ? true : false);
  auto g = [](auto v) {
    struct W { decltype(v) inner; };
    return W{v};
  };
  checks.fail_if("g-result-7", (g(7).inner != 7) ? true : false);
  checks.fail_if("g-result-2", (g(2.5).inner != 2.5) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
