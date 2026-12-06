// CHECKS: box-select static-cast fixture-box fixture-as-rvalue
#include "../coverage-checks.h"
// EXIT: 0
namespace fixture {
struct Box {
  int value;

  int select() &;
  int select() &&;
  int read_lvalue() & { return value; }
};
int Box::select() && { return this->read_lvalue() + 20; }
int Box::select() & { return value + 10; }

Box&& as_rvalue(Box& box) { return static_cast<Box&&>(box); }
}

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  fixture::Box box{4};
  checks.fail_if("box-select", (box.select() != 14) ? true : false);
  checks.fail_if("static-cast", (static_cast<fixture::Box&&>(box).select() != 24) ? true : false);
  checks.fail_if("fixture-box", (fixture::Box{5}.select() != 25) ? true : false);
  checks.fail_if("fixture-as-rvalue", (fixture::as_rvalue(box).select() != 24) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
