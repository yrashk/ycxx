// CHECKS: copied from-integer destination-member-value destination-marker
#include "../../coverage-checks.h"
struct Leaf {
    int value;

    Leaf& operator=(const Leaf& source) {
        value = source.value + 1;
        return *this;
    }
};

struct Whole {
    Leaf member;
    int marker;

    Whole& operator=(int value) {
        marker = value;
        return *this;
    }
};

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
    const Whole source{{17}, 31};
    Whole destination{{5}, 7};

    Whole& copied = (destination = source);
    checks.fail_if("copied", bool(&copied != &destination || destination.member.value != 18 || destination.marker != 31));

    Whole& from_integer = (destination = 43);
    checks.check("from-integer", bool(&from_integer == &destination));
    checks.check("destination-member-value", bool(destination.member.value == 18));
    checks.check("destination-marker", bool(destination.marker == 43));
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
