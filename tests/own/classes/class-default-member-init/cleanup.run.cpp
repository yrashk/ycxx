// CHECKS: strings-text-size owners-first-id destroyed-2 destroyed-4
#include "../../coverage-checks.h"
// [class.base.init]/9, [class.dtor]: members with nontrivial destructors initialized by their
// defaults, destroyed with the object (#118).
#include <string>
#include <vector>

int destroyed = 0;
struct Counted {
  int id;
  Counted(int i) : id(i) {}
  ~Counted() { ++destroyed; }
};

struct Strings { std::string text = "abc"; std::vector<int> values{1, 2, 3}; };
struct Owners { Counted first{1}; Counted second = Counted(2); };

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  {
    Strings strings;
    checks.fail_if("strings-text-size", (strings.text.size() != 3 || strings.values.size() != 3 || strings.values[2] != 3) ? true : false);
  }
  {
    Owners owners;
    checks.fail_if("owners-first-id", (owners.first.id != 1 || owners.second.id != 2) ? true : false);
  }
  checks.fail_if("destroyed-2", (destroyed != 2) ? true : false);
  Owners* heap = new Owners;
  delete heap;
  checks.fail_if("destroyed-4", (destroyed != 4) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
