// CHECKS: copies-before b-arr-0 a-arr-1 copies-mid c-arr-1
#include "../coverage-checks.h"
// Local classes (#117), spec-only: a local class gets an implicitly-declared copy constructor and
// copy assignment operator that copy every member, including arrays; a user-provided copy
// constructor of a member's local class is used by them ([class.copy.ctor], [class.copy.assign]).
using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  struct Counted {
    int* copies;
    int v;
    Counted(int* c, int x) : copies(c), v(x) {}
    Counted(const Counted& o) : copies(o.copies), v(o.v) { ++*copies; }
    Counted& operator=(const Counted& o) {
      v = o.v;
      ++*copies;
      return *this;
    }
  };
  struct Box {
    int arr[3];
    Counted c;
  };
  int copies = 0;
  Box a{{1, 2, 3}, Counted(&copies, 4)};
  int before = copies;
  Box b = a;
  checks.fail_if("copies-before", (copies != before + 1) ? true : false);
  checks.fail_if("b-arr-0", (b.arr[0] != 1 || b.arr[2] != 3 || b.c.v != 4) ? true : false);
  b.arr[1] = 20;
  checks.fail_if("a-arr-1", (a.arr[1] != 2) ? true : false);
  Box c{{0, 0, 0}, Counted(&copies, 0)};
  int mid = copies;
  c = b;
  checks.fail_if("copies-mid", (copies != mid + 1) ? true : false);
  checks.fail_if("c-arr-1", (c.arr[1] != 20 || c.c.v != 4) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
