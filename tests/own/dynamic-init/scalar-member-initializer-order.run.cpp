// CHECKS: namespace-order first-default explicit-aggregate repeated-default
// CHECKS: automatic-object-control
#include "../coverage-checks.h"
// EXIT: 0
int calls;

int next() {
    return ++calls;
}

struct Record {
    int zero;
    int first = next();
    int derived = first + 1;
};

extern Record one;
int observe_zero_storage() {
    return one.first + calls;
}

int before = observe_zero_storage();
Record one;
int between = one.derived;
Record two{4, 20};
Record three;

using Coverage = ycxx_test::Checks<5>;

int exercise(Coverage& checks) {
    if (checks.fail_if("namespace-order", before != 0 || between != 2 || calls != 2))
      return 1;
    if (checks.fail_if("first-default", one.zero != 0 || one.first != 1 || one.derived != 2))
      return 2;
    if (checks.fail_if("explicit-aggregate", two.zero != 4 || two.first != 20 || two.derived != 21))
      return 3;
    if (checks.fail_if("repeated-default", three.zero != 0 || three.first != 2 || three.derived != 3))
      return 4;
    Record automatic{5, 30};
    if (checks.fail_if("automatic-object-control", automatic.derived != 31 || calls != 2))
      return 5;
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status;
}
