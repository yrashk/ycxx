// CHECKS: alias const-cast-read-only value-nonnull
#include "../coverage-checks.h"
// #1424, [expr.const.cast]: pointer casts keep the designated object and null value.
template<class T>
T* writable(const T* pointer) {
  return const_cast<T*>(pointer);
}

int value = 3;
int calls = 0;

const int* observe() {
  ++calls;
  return &value;
}

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  int* alias = writable(observe());
  if (checks.fail_if("alias", (alias != &value || calls != 1) ? true : false))
    return 1;
  *alias = 7;

  const void* read_only = alias;
  volatile void* volatile_view = alias;
  const volatile void* both = alias;
  checks.fail_if("const-cast-read-only", (const_cast<void*>(read_only) != alias ||
      const_cast<void*>(volatile_view) != alias ||
      const_cast<void*>(both) != alias) ? true : false);
  *static_cast<int*>(const_cast<void*>(both)) = 13;

  const int* null = nullptr;
  const int final_status = value == 13 && const_cast<int*>(null) == nullptr ? 0 : 3;
  checks.check("value-nonnull", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
