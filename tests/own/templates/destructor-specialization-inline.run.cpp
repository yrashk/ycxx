// CHECKS: order-3 order-37
#include "../coverage-checks.h"
// [temp.expl.spec], [class.dtor]: an explicitly specialized member destructor
// runs for its specialization; a neighboring specialization uses the primary.
// EXIT: 0

int order;

template<class T>
struct Cell {
  ~Cell() { order = order * 10 + 3; }
};

template<> inline Cell<int>::~Cell() { order = order * 10 + 7; }

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  {
    Cell<int> specialized;
    {
      Cell<char> primary;
    }
    checks.fail_if("order-3", (order != 3) ? true : false);
  }
  const int final_status = order != 37;
  checks.check("order-37", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
