// CHECKS: kind-of-9 kind-of-104 kind-of-103 kind-of-1 ends
#include "../../coverage-checks.h"
// #157 [class.default.ctor], [class.copy.ctor], [class.virtual]: a defaulted constructor of a
// polymorphic class installs its own class's table. A copy does not take the source's dynamic type.
// EXIT: 0
int ends = 0;

struct M {
  int tag = 4;
  M() noexcept = default;
  M(const M&) noexcept = default;
  virtual ~M();
  virtual int kind() const noexcept { return tag; }
};
M::~M() { ++ends; }

struct D : M {
  int own;
  D() noexcept = default;
  D(const D&) noexcept = default;
  D(D&&) noexcept = default;
  int kind() const noexcept override { return 100 + tag + own; }
};

int kind_of(const M& m) noexcept { return m.kind(); }

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  {
    M a;
    M b(a);
    a.tag = 9;
    checks.fail_if("kind-of-9", (kind_of(a) != 9 || kind_of(b) != 4) ? true : false);
    D d = D();
    checks.fail_if("kind-of-104", (kind_of(d) != 104) ? true : false);
    d.own = 2;
    d.tag = 1;
    D e(d);
    D f(static_cast<D&&>(d));
    checks.fail_if("kind-of-103", (kind_of(e) != 103 || kind_of(f) != 103) ? true : false);
    M sliced(e);
    checks.fail_if("kind-of-1", (kind_of(sliced) != 1) ? true : false);
  }
  const int final_status = ends == 6 ? 0 : 5;
  checks.check("ends", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
