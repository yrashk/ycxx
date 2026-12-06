// CHECKS: valued-slot-key summed-slot-total empty-slot-key scalar-slot made-slot-total pair-first
// CHECKS: nested-first-key listed-slot-value
#include "../../coverage-checks.h"
// [temp.inst]/3, [class.mem.general]: a specialization's default member initializer of class
// type is instantiated where an initialization uses it (#118).
struct KV { int key; int value; };
struct Sum {
  int total = 0;
  Sum(int a, int b) : total(a + b) {}
};

template <class T> struct Valued { T slot{1, 2}; };
template <class T> struct Empty { T slot{}; };
template <class T> struct Made { T slot = T(3, 4); };
template <class T> struct Pair {
  T first{};
  KV second{5, 6};
};

using Coverage = ycxx_test::Checks<8>;

static int exercise(Coverage& checks) {
  Valued<KV> valued;
  checks.fail_if("valued-slot-key", (valued.slot.key != 1 || valued.slot.value != 2) ? true : false);
  Valued<Sum> summed;
  checks.fail_if("summed-slot-total", (summed.slot.total != 3) ? true : false);
  Empty<KV> empty;
  checks.fail_if("empty-slot-key", (empty.slot.key != 0 || empty.slot.value != 0) ? true : false);
  Empty<int> scalar;  // a scalar default keeps its constant value
  checks.fail_if("scalar-slot", (scalar.slot != 0) ? true : false);
  Made<Sum> made;
  checks.fail_if("made-slot-total", (made.slot.total != 7) ? true : false);
  Pair<int> pair{1};
  checks.fail_if("pair-first", (pair.first != 1 || pair.second.key != 5 || pair.second.value != 6) ? true : false);
  Pair<KV> nested;
  checks.fail_if("nested-first-key", (nested.first.key != 0 || nested.second.value != 6) ? true : false);
  Valued<KV> listed{};
  checks.fail_if("listed-slot-value", (listed.slot.value != 2) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
