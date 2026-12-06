// CHECKS: integer-parameter long-parameter
#include "../coverage-checks.h"
// [basic.def.odr], [expr.prim.lambda.capture]: reading the constant member by value needs no capture.
struct Format { int width; };

template<class T>
int render(T value) {
    constexpr Format format{4};
    auto add_width = [](T input) {
        int width = format.width;
        return static_cast<int>(input) + width;
    };
    return add_width(value);
}

using Coverage = ycxx_test::Checks<2>;

int exercise(Coverage& checks) {
    checks.check("integer-parameter", !(render(1) != 5));
    checks.check("long-parameter", !(render(-2L) != 2));
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
