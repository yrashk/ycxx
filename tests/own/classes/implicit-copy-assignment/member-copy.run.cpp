// CHECKS: result trace destination-first-tag self
#include "../../coverage-checks.h"
int trace = 0;

struct Leaf {
    int tag;
    int value;

    Leaf& operator=(const Leaf& other) {
        trace = trace * 10 + tag;
        value = other.value + tag;
        return *this;
    }
};

struct Nested {
    Leaf second;
};

struct Holder {
    Leaf first;
    int scalar;
    Nested nested;
};

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
    const Holder source{{3, 41}, 61, {{4, 71}}};
    Holder destination{{1, 5}, 7, {{2, 9}}};
    Holder& result = (destination = source);

    checks.fail_if("result", (&result != &destination) ? true : false);
    checks.fail_if("trace", (trace != 12) ? true : false);
    checks.fail_if("destination-first-tag", (destination.first.tag != 1 || destination.first.value != 42 ||
        destination.scalar != 61 || destination.nested.second.tag != 2 ||
        destination.nested.second.value != 73) ? true : false);

    trace = 0;
    const Holder& alias = destination;
    Holder& self = (destination = alias);
    const int final_status = &self == &destination && trace == 12 && destination.first.value == 43 &&
                   destination.scalar == 61 && destination.nested.second.value == 75
               ? 0
               : 4;
    checks.check("self", final_status == 0);
    return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
