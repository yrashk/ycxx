// CHECKS: result destination-member-value
#include "../../coverage-checks.h"
struct Holder;

struct Leaf {
    int value;

private:
    friend struct Holder;

    Leaf& operator=(const Leaf& other) {
        value = other.value + 1;
        return *this;
    }
};

struct Holder {
    Leaf member;
};

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
    Holder destination{{5}};
    const Holder source{{37}};
    Holder& result = (destination = source);
    checks.check("result", bool(&result == &destination));
    checks.check("destination-member-value", bool(destination.member.value == 38));
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
