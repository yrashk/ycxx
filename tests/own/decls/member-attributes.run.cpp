// CHECKS: reading-value reading-data
#include "../coverage-checks.h"
// [class.mem.general]: the member declaration may start with an attribute-specifier-seq.
// EXIT: 0
class Reading {
public:
    [[nodiscard("use the reading")]] int value() const;
    [[maybe_unused]] int data;
};

int Reading::value() const {
    return data + 1;
}

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
    const Reading reading{41};
    checks.check("reading-value", bool(reading.value() == 42));
    checks.check("reading-data", bool(reading.data == 41));
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
