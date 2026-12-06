// CHECKS: choose-by-arity choose-by-sibling
#include "../coverage-checks.h"
// [over.match.viable], [over.ics.list] (#231)
// EXIT: 0
int choose_by_arity(int value) { return 10 + value; }
int choose_by_arity(const int&, int);

struct Constructed {
    Constructed(int);
};

int choose_by_sibling(int value, const int* sibling) {
    return 20 + value + *sibling;
}

int choose_by_sibling(Constructed, int*);

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
    const int sibling = 7;
    checks.fail_if("choose-by-arity", (choose_by_arity({3}) != 13) ? true : false);
    checks.fail_if("choose-by-sibling", (choose_by_sibling({5}, &sibling) != 32) ? true : false);
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
