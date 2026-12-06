// CHECKS: empty-capture-pack single-capture multiple-captures independent-capture-values
#include "../coverage-checks.h"
// [expr.prim.lambda.capture]: capture a snapshot and an alias for each argument.
int digit(int value) { return value; }
int digit(double value) { return static_cast<int>(2 * value); }

template<class... T>
bool check(int expected_copy, int expected_ref, T*... values) {
    auto read = [...values = *values + 1, &...refs = *values] {
        if (sizeof...(values) != sizeof...(T) || sizeof...(refs) != sizeof...(T))
            return -1;
        int copies = 0;
        int refs_seen = 0;
        ((copies = 10 * copies + digit(values)), ...);
        ((refs_seen = 10 * refs_seen + digit(refs)), ...);
        ((refs += 1), ...);
        return 100 * copies + refs_seen;
    };
    ((*values += 2), ...);
    return read() == 100 * expected_copy + expected_ref;
}

using Coverage = ycxx_test::Checks<4>;

int exercise(Coverage& checks) {
    if (checks.fail_if("empty-capture-pack", !check(0, 0)))
      return 1;
    int one = 2;
    if (checks.fail_if("single-capture", !check(3, 4, &one) || one != 5))
      return 2;
    int first = 1;
    double second = 1.5;
    if (checks.fail_if("multiple-captures", !check(25, 37, &first, &second) || first != 4 || second != 4.5))
      return 3;
    int third = 3, fourth = 4;
    const int final_status = !check(45, 56, &third, &fourth) || third != 6 || fourth != 7;
    checks.check("independent-capture-values", final_status == 0);
    return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status;
}
