// CHECKS: address sizeof local-1-c
#include "../../coverage-checks.h"
// [dcl.align], [basic.align]: objects and arrays of class template specializations with a
// dependent class-head alignment (#303).
// EXIT: 0
template <class T> struct alignas(T) Slot { char c; };
template <class T, unsigned long N> struct Row { Slot<T> slots[N]; };
Slot<long> global;

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  Slot<long> local[3];
  Row<int, 2> row;
  local[1].c = 4;
  row.slots[1].c = 5;
  const auto address = reinterpret_cast<unsigned long>(&local[1]);
  const auto global_address = reinterpret_cast<unsigned long>(&global);
  checks.fail_if("address", (address % 8 != 0 || global_address % 8 != 0) ? true : false);
  checks.fail_if("sizeof", (sizeof local != 24 || sizeof row != 8 || alignof(Row<int, 2>) != 4) ? true : false);
  const int final_status = local[1].c + row.slots[1].c == 9 ? 0 : 3;
  checks.check("local-1-c", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
