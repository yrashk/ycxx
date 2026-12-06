// CHECKS: read-6 read-19
#include "../../coverage-checks.h"
// [temp.arg.nontype], [conv.ptr]
int sensor = 6;

template<const void* Address> struct Erased {
  static int read() noexcept { return *static_cast<const int*>(Address); }
};

int (*erased_reader())() noexcept {
  return &Erased<static_cast<const void*>(&sensor)>::read;
}

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  auto read = erased_reader();
  checks.fail_if("read-6", (read() != 6) ? true : false);
  sensor = 19;
  const int final_status = read() == 19 ? 0 : 2;
  checks.check("read-19", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
