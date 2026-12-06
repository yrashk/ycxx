// CHECKS: delegated-template-value single-destruction
#include "../coverage-checks.h"
// The target constructs the delegator's own object, and the object is destroyed once
// ([class.base.init]/6, [class.dtor]). #1139.
int dtors;

template <class T>
struct S {
    int v;
    S* self;
    S(T x, int) : v(x.get()), self(this) {}
    S(T x) : S(x, 0) {
        if (self != this) v = -100;
        v += 1;
    }
    ~S() { ++dtors; }
};

struct G {
    int get() const { return 5; }
};

using Coverage = ycxx_test::Checks<2>;

int exercise(Coverage& checks) {
    {
        S<G> s(G{});
        if (checks.fail_if("delegated-template-value", s.v != 6))
          return 1;
    }
    const int final_status = dtors == 1 ? 0 : 2;
    checks.check("single-destruction", final_status == 0);
    return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status;
}
