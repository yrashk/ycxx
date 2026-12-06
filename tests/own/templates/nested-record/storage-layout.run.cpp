// CHECKS: entries-0-data-2 payload next first
#include "../../coverage-checks.h"
// EXIT: 0
// [class.nest], [temp.dep.type], [dcl.align], [dcl.array]
template<unsigned Len, unsigned Align>
struct Storage {
  struct type {
    alignas(Align) unsigned char data[Len];
  };
};

template<unsigned L, unsigned A>
using StorageType = typename Storage<L, A>::type;

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  StorageType<3, 8> entries[2];
  entries[0].data[2] = 17;
  entries[1].data[0] = 23;
  checks.fail_if("entries-0-data-2", (entries[0].data[2] != 17 || entries[1].data[0] != 23) ? true : false);

  // The supported native targets use LP64.
  unsigned long first = reinterpret_cast<unsigned long>(&entries[0]);
  unsigned long next = reinterpret_cast<unsigned long>(&entries[1]);
  unsigned long payload = reinterpret_cast<unsigned long>(&entries[0].data[0]);
  checks.fail_if("payload", (payload != first) ? true : false);
  checks.fail_if("next", (next - first != 8) ? true : false);
  checks.fail_if("first", (first % 8 != 0) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
