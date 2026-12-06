// CHECKS: later-add-value later-subtract-value first-add-value
#include "../coverage-checks.h"
// #813 [dcl.ambig.res], [stmt.ambig].
// EXIT: 0
struct Tag {
  int value;
  Tag(int n) : value(n) {}
};

struct Holder {
  int value;
  Holder(Tag first, Tag second) : value(first.value * 10 + second.value) {}
};

Holder named_parameters(Tag(a), Tag(b));
Holder adjusted_factory(Tag(), Tag());
static_assert(__is_same(decltype(named_parameters), Holder(Tag, Tag)));
static_assert(__is_same(decltype(adjusted_factory), Holder(Tag(*)(), Tag(*)())));

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  int n = 6;
  Holder later_add(Tag(n), Tag(n + 1));
  Holder later_subtract(Tag(n), Tag((n) - 1));
  Holder first_add(Tag(n + 1), Tag(n));
  checks.fail_if("later-add-value", bool(later_add.value != 67));
  checks.fail_if("later-subtract-value", bool(later_subtract.value != 65));
  checks.fail_if("first-add-value", bool(first_add.value != 76));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
