// CHECKS: copies to-m-x
#include "../../coverage-checks.h"
// #244 [class.copy.ctor]/8, 14: an implicit move constructor moves a member by its own defaulted move,
// not by its copy.
// EXIT: 0
int copies = 0;
struct Member {
  int x;
  Member() : x(1) {}
  Member(const Member& m) : x(m.x) { ++copies; }
  Member(Member&&) = default;
};
struct Holder { Member m; };

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  Holder h;
  Holder to(static_cast<Holder&&>(h));
  checks.check("copies", bool(copies == 0));
  checks.check("to-m-x", bool(to.m.x == 1));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
