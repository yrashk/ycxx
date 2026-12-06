// CHECKS: a-balance a-report
#include "../coverage-checks.h"
// θ step 2 (#280), spec-only: lambdas in member functions that read and write members and call other
// member functions through the captured `this` ([expr.prim.lambda.capture], [class.mfct.non.static]).
struct Account {
  int balance;
  int ops;
  void note() { ++ops; }
  int twice() const { return balance * 2; }
  void apply(int d) {
    auto deposit = [this](int amount) { balance += amount; note(); };
    deposit(d);
    deposit(d);
  }
  int report() const {
    auto r = [this] { return twice() + ops; };
    return r();
  }
};

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  Account a{10, 0};
  a.apply(5);
  checks.fail_if("a-balance", (a.balance != 20 || a.ops != 2) ? true : false);
  checks.fail_if("a-report", (a.report() != 42) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
