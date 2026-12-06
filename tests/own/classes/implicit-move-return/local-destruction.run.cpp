// CHECKS: result-value moves result-destructions moved-from-destructions
#include "../../coverage-checks.h"
// [stmt.return], [class.copy.elision]: the local has a different class type
// from the result, so initialization moves its base subobject before cleanup.
// EXIT: 0
int moves;
int moved_from_destructions;
int result_destructions;

struct Result {
  int value;

  Result(int n) : value(n) {}
  Result(const Result&) = delete;
  Result(Result&& other) : value(other.value) {
    ++moves;
    other.value = 0;
  }
  ~Result() {
    if (value == 0) ++moved_from_destructions;
    else ++result_destructions;
  }
};

struct Local : Result {
  Local(int value) : Result(value) {}
};

Result make_result() {
  Local local(47);
  return local;
}

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  {
    Result result = make_result();
    checks.fail_if("result-value", (result.value != 47) ? true : false);
    checks.fail_if("moves", (moves != 1 || moved_from_destructions != 1) ? true : false);
    checks.fail_if("result-destructions", (result_destructions != 0) ? true : false);
  }
  const int final_status = moved_from_destructions != 1 || result_destructions != 1;
  checks.check("moved-from-destructions", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
