// CHECKS: read-11 read-17
#include "../../coverage-checks.h"
// [temp.arg.nontype], [dcl.array]
extern int samples[];
int samples[3] = {7, 11, 13};

template<int (*Address)[3]> struct Bounded {
  static int read() noexcept { return (*Address)[1]; }
};

int (*array_reader())() noexcept {
  return &Bounded<&samples>::read;
}

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  auto read = array_reader();
  checks.fail_if("read-11", (read() != 11) ? true : false);
  samples[1] = 17;
  const int final_status = read() == 17 ? 0 : 2;
  checks.check("read-17", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
