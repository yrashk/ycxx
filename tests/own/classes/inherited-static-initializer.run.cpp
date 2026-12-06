// CHECKS: inherited-unqualified inherited-allowed prior-selected self-self
#include "../coverage-checks.h"
// [basic.scope.class], [class.member.lookup], [class.static.data], [basic.scope.pdecl]
constexpr int seed = 5;
using width = char;
struct Base {
  static constexpr int seed = 42;
  static constexpr int width = 0;
protected:
  static constexpr int permission = 11;
};
struct Inherited : Base {
  inline static int unqualified = seed;
  inline static int qualified = Base::seed;
  inline static int allowed = permission;
  inline static int bytes = sizeof(width);
};
struct Prior : Base {
  static constexpr int seed = 23;
  inline static int selected = seed;
};
struct Same : Base {
  inline static const int seed = 31, selected = seed;
};
struct SelfBase {
  static constexpr char self = 0;
};
struct Self : SelfBase {
  inline static int self = sizeof(self);
};

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  checks.fail_if("inherited-unqualified", (Inherited::unqualified != 42 || Inherited::qualified != 42) ? true : false);
  checks.fail_if("inherited-allowed", (Inherited::allowed != 11 || Inherited::bytes != sizeof(int)) ? true : false);
  checks.fail_if("prior-selected", (Prior::selected != 23 || Same::selected != 31) ? true : false);
  checks.fail_if("self-self", (Self::self != sizeof(int)) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
