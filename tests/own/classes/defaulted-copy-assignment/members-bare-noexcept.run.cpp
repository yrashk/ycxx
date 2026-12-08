// CHECKS: result calls destination-first-value destination-second-value
#include "../../coverage-checks.h"
// STDOUT: assigned members in declaration order
// [class.copy.assign], [dcl.fct.def.default]
extern "C" int puts(const char*);

int calls = 0;

struct Member {
    int value;

    Member& operator=(const Member& source) {
        calls = calls * 10 + source.value;
        value = source.value + 100;
        return *this;
    }
};

struct Record {
    Member first;
    int count;
    Member second;

    Record& operator=(const Record&) noexcept = default;
};

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
    const Record source{{2}, 7, {9}};
    Record destination{{1}, 0, {3}};
    Record& result = destination = source;
    checks.fail_if("result", (&result != &destination) ? true : false);
    checks.fail_if("calls", (calls != 29) ? true : false);
    checks.fail_if("destination-first-value", (destination.first.value != 102 || destination.count != 7) ? true : false);
    checks.fail_if("destination-second-value", (destination.second.value != 109) ? true : false);

    puts("assigned members in declaration order");
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
