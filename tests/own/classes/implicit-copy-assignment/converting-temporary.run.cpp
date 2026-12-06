// CHECKS: result value-payload trace
#include "../../coverage-checks.h"
int trace;

struct Value {
    int payload;
    Value(int input) {
        trace = trace * 10 + 1;
        payload = input;
    }
};

Value& destination(Value& value) {
    trace = trace * 10 + 2;
    return value;
}

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
    Value value(3);
    trace = 0;
    Value& result = (destination(value) = 42);
    checks.check("result", bool(&result == &value));
    checks.check("value-payload", bool(value.payload == 42));
    checks.check("trace", bool(trace == 12));
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
