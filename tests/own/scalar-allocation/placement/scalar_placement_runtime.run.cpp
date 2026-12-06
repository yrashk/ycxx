// CHECKS: placement-address initialized-object evaluation-order single-evaluation
#include "../../coverage-checks.h"
using Size = decltype(sizeof(0));

constexpr void* operator new(Size, void* pointer) noexcept {
    return pointer;
}

void* placement_address(int* storage, int* phase, int* calls) noexcept {
    ++*calls;
    *phase = *phase * 10 + 1;
    return storage;
}

using Coverage = ycxx_test::Checks<4>;

int exercise(Coverage& checks) {
    int storage = 0;
    int phase = 0;
    int calls = 0;

    int* placed = new (placement_address(&storage, &phase, &calls))
        int((phase = phase * 10 + 2, 73));
    if (checks.fail_if("placement-address", placed != &storage))
      return 1;
    if (checks.fail_if("initialized-object", *placed != 73 || storage != 73))
      return 2;
    if (checks.fail_if("evaluation-order", phase != 12))
      return 3;
    if (checks.fail_if("single-evaluation", calls != 1))
      return 4;
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status;
}
