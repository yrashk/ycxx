// CHECKS: named-select box
#include "../coverage-checks.h"
// EXIT: 0
namespace fixture {
struct Box {
  int value;

  int& select() & { return value; }
  int select() && { return value + 20; }
  int read() & { return this->select(); }
};
}

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  fixture::Box box{4};
  box.select() = 7;
  fixture::Box&& named = static_cast<fixture::Box&&>(box);
  checks.fail_if("named-select", (named.select() != 7) ? true : false);
  checks.fail_if("box", ((&box)->read() != 7) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
