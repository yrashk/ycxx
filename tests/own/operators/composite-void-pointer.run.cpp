// CHECKS: first-same first selected static-cast-erased-nonnull
#include "../coverage-checks.h"
// [expr.type], [expr.eq], [expr.rel], [expr.cond], [conv.ptr]
using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  int values[3] = {10, 20, 30};
  const int* first = values;
  volatile void* last = values + 2;
  const void* same = values;
  checks.fail_if("first-same", (!(first == same && same == first && first != last && last != first)) ? true : false);
  checks.fail_if("first", (!(first < last && last > first && first <= last && last >= first)) ? true : false);

  bool pick_first = values[0] == 10;
  static_assert(__is_same(decltype(pick_first ? first : last), const volatile void*));
  static_assert(__is_same(decltype(pick_first ? last : first), const volatile void*));
  auto selected = pick_first ? first : last;
  auto reverse = pick_first ? last : first;
  checks.fail_if("selected", (selected != same || reverse != last) ? true : false);

  int* mutable_first = values;
  void* erased = mutable_first;
  checks.fail_if("static-cast-erased-nonnull", (static_cast<int*>(erased) != mutable_first || mutable_first == nullptr) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
