// CHECKS: copies-1 f-result copies-1-2 copies-2 g-result dtors-1 dtors-2 r-result copies-3
// CHECKS: dtors-4
#include "../coverage-checks.h"
// θ step 2 (#280), spec-only: capturing an object of class type by copy copy-initializes the closure's
// member with the copy constructor, copying a closure copies it again, and destroying the closure object
// destroys the member; capture by reference copies nothing ([expr.prim.lambda.capture],
// [expr.prim.lambda.closure], [class.copy.ctor], [class.dtor]).
int copies, dtors;

struct T {
  int v;
  T(int x) : v(x) {}
  T(const T& o) : v(o.v) { ++copies; }
  ~T() { ++dtors; }
};

using Coverage = ycxx_test::Checks<10>;

static int exercise(Coverage& checks) {
  {
    T t(5);
    {
      auto f = [t] { return t.v; };
      checks.fail_if("copies-1", (copies != 1) ? true : false);
      checks.fail_if("f-result", (f() != 5) ? true : false);
      checks.fail_if("copies-1-2", (copies != 1) ? true : false);
      {
        auto g = f;
        checks.fail_if("copies-2", (copies != 2) ? true : false);
        checks.fail_if("g-result", (g() != 5) ? true : false);
      }
      checks.fail_if("dtors-1", (dtors != 1) ? true : false);
    }
    checks.fail_if("dtors-2", (dtors != 2) ? true : false);
    auto r = [&t] { return t.v; };
    checks.fail_if("r-result", (r() != 5 || copies != 2) ? true : false);
    auto i = [u = t] { return u.v + 1; };
    checks.fail_if("copies-3", (copies != 3 || i() != 6) ? true : false);
  }
  checks.fail_if("dtors-4", (dtors != 4) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
