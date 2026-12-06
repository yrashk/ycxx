// CHECKS: result-base-value result-supplied calls
#include "../coverage-checks.h"
struct B {
    int base_value;
};

struct D : public B {
    int supplied;
    int omitted;
};

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
    B source{17};
    int calls = 0;
    D result(source, (++calls, source.base_value = 43, 29));

    checks.fail_if("result-base-value", (result.base_value != 17 || source.base_value != 43) ? true : false);
    checks.fail_if("result-supplied", (result.supplied != 29 || result.omitted != 0) ? true : false);
    const int final_status = calls == 1 ? 0 : 3;
    checks.check("calls", final_status == 0);
    return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
