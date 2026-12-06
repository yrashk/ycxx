// CHECKS: placed calls
#include "../../coverage-checks.h"
using Size = decltype(sizeof(0));

constexpr void* operator new(Size, void* pointer) noexcept {
    return pointer;
}

int storage = 0;
int calls = 0;

int* placed = new (&storage) int((calls = calls + 1, 41));

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
    checks.fail_if("placed", (placed != &storage || *placed != 41 || storage != 41) ? true : false);
    const int final_status = calls == 1 ? 0 : 2;
    checks.check("calls", final_status == 0);
    return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
