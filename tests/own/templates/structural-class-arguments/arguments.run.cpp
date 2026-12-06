// CHECKS: structural-value canonical-specialization runtime-specialization-calls
#include "../../coverage-checks.h"
// #317: class arguments identify a specialization by type and field values
// ([temp.arg.nontype], [temp.type]).
// EXIT: 0
struct Offset {
  int x;
  int y;
};

using OffsetAlias = Offset;
constexpr Offset named{3, -2};

template<Offset Value>
int sum() {
  return Value.x + Value.y;
}

using Coverage = ycxx_test::Checks<3>;

int exercise(Coverage& checks) {
  if (checks.fail_if("structural-value", sum<Offset{1, -1}>() != 0))
    return 1;

  int (*from_name)() = &sum<named>;
  int (*from_braces)() = &sum<OffsetAlias{3, -2}>;
  int (*other)() = &sum<Offset{4, -3}>;
  if (checks.fail_if("canonical-specialization", from_name != from_braces || from_name == other))
    return 2;
  const int final_status = from_name() == 1 && other() == 1 ? 0 : 3;
  checks.check("runtime-specialization-calls", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status;
}
