// CHECKS: double-list int-list tracked-values vector-copy empty-list
#include "../coverage-checks.h"
// #329: std::vector's initializer-list constructor wins list-initialization
// ([over.match.list]/1.1): `std::vector<int>{3, 4}` holds 3 and 4, not three 4s.
#include <vector>

using Coverage = ycxx_test::Checks<5>;

int exercise(Coverage& checks) {
  std::vector<double> d{1.5, 2.5};
  if (checks.fail_if("double-list", d.size() != 2 || d[0] != 1.5 || d[1] != 2.5))
    return 1;
  std::vector<int> v{3, 4};
  if (checks.fail_if("int-list", v.size() != 2 || v[0] != 3 || v[1] != 4))
    return 2;
  std::vector<int> counted(3, 4);
  if (checks.fail_if("tracked-values", counted.size() != 3 || counted[2] != 4))
    return 3;
  std::vector<int> copied = {5, 6, 7};
  if (checks.fail_if("vector-copy", copied.size() != 3 || copied[2] != 7))
    return 4;
  std::vector<int> empty{};
  if (checks.fail_if("empty-list", !empty.empty()))
    return 5;
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status;
}
