// CHECKS: trace result destination-member-value
#include "../../coverage-checks.h"
int trace = 0;

struct Leaf {
    int value;

    Leaf& operator=(const Leaf& other) {
        trace = trace * 10 + 3;
        value = other.value;
        return *this;
    }
};

struct Holder {
    Leaf member;
};

Holder& select_left(Holder& object) {
    trace = trace * 10 + 2;
    return object;
}

const Holder& select_right(const Holder& object) {
    trace = trace * 10 + 1;
    return object;
}

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
    Holder destination{{7}};
    const Holder source{{37}};
    Holder& result = (select_left(destination) = select_right(source));
    checks.check("trace", bool(trace == 123));
    checks.check("result", bool(&result == &destination));
    checks.check("destination-member-value", bool(destination.member.value == 37));
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
