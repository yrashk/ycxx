// CHECKS: store-direct-42 store-cells-0 store-copied-cells-0 store-empty store-unwritten-0
// CHECKS: store-pointers-0-null store-direct-51
#include "../coverage-checks.h"
// [class.static.data], [dcl.init.list], [dcl.init.aggr], [basic.scope.pdecl]
// EXIT: 0

int target = 9;
char width;

struct Store {
  static constexpr int seed = 41;
  inline static int direct{seed + 1};
  inline static int copied = {17};
  inline static int width{sizeof(width)};
  inline static int cells[3]{seed, 22};
  inline static int copied_cells[2] = {17, 22};
  inline static int empty{};
  inline static int empty_cells[2] = {};
  inline static int unwritten[2];
  inline static int assigned = 23;
  inline static int* pointers[2] = {&target};
  inline static double scale{1.25};
  static constexpr int constant = {7};
};

static_assert(Store::constant == 7);

using Coverage = ycxx_test::Checks<7>;

static int exercise(Coverage& checks) {
  checks.fail_if("store-direct-42", (Store::direct != 42 || Store::copied != 17 || Store::width != sizeof(int)) ? true : false);
  checks.fail_if("store-cells-0", (Store::cells[0] != 41 || Store::cells[1] != 22 || Store::cells[2] != 0) ? true : false);
  checks.fail_if("store-copied-cells-0", (Store::copied_cells[0] != 17 || Store::copied_cells[1] != 22) ? true : false);
  checks.fail_if("store-empty", (Store::empty != 0 || Store::empty_cells[0] != 0 || Store::empty_cells[1] != 0) ? true : false);
  checks.fail_if("store-unwritten-0", (Store::unwritten[0] != 0 || Store::unwritten[1] != 0 || Store::assigned != 23) ? true : false);
  checks.fail_if("store-pointers-0-null", (Store::pointers[0] != &target || Store::pointers[1] != nullptr || Store::scale != 1.25) ? true : false);
  int* storage = &Store::direct;
  *storage += *Store::pointers[0];
  const int final_status = Store::direct != 51;
  checks.check("store-direct-51", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
