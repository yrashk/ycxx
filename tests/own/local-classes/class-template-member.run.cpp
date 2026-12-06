// CHECKS: ai-add-scoped-5 ai-add-scoped-15 ai-closed ad-add-scoped ad-closed
#include "../coverage-checks.h"
// Local classes (#117), spec-only: a local class in a member function of a class template uses the
// template parameter and calls a member of the enclosing class through a reference member from
// its destructor; two specializations give two local classes ([temp.inst], [class.local],
// [class.dtor]).
template <class T> struct Acc {
  T total{};
  int closed = 0;
  void close() { ++closed; }
  T add_scoped(T a, T b) {
    struct Scope {
      Acc& owner;
      T sum;
      ~Scope() {
        owner.total = owner.total + sum;
        owner.close();
      }
    };
    {
      Scope s{*this, a + b};
    }
    return total;
  }
};

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  Acc<int> ai;
  checks.fail_if("ai-add-scoped-5", (ai.add_scoped(2, 3) != 5) ? true : false);
  checks.fail_if("ai-add-scoped-15", (ai.add_scoped(10, 0) != 15) ? true : false);
  checks.fail_if("ai-closed", (ai.closed != 2) ? true : false);
  Acc<double> ad;
  checks.fail_if("ad-add-scoped", (ad.add_scoped(0.25, 0.5) != 0.75) ? true : false);
  checks.fail_if("ad-closed", (ad.closed != 1) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
