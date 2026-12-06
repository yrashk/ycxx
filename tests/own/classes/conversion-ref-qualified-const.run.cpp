// CHECKS: static-cast-source static-cast-static-cast
#include "../coverage-checks.h"
struct Source {
    operator int() const & { return 21; }
    operator int() const && { return 42; }
};

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
    const Source source{};
    checks.fail_if("static-cast-source", bool(static_cast<int>(source) != 21));
    checks.fail_if("static-cast-static-cast", bool(static_cast<int>(static_cast<const Source&&>(source)) != 42));
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
