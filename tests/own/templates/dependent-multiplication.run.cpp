// CHECKS: input product
#include "../coverage-checks.h"
struct Factor { int value; };

int product;

void operator*(Factor factor, int input) { product = factor.value * input; }

struct Values {
  using Type = int;
  static constexpr Factor x{7};
};

template<class T>
int multiply(int i) {
  typename T::Type* retained = &i;
  {
    T::x * i;
  }
  return *retained;
}

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  const int input = multiply<Values>(3);
  checks.fail_if("input", bool(input != 3));
  checks.fail_if("product", bool(product != 21));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
