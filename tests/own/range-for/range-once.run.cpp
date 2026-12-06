// CHECKS: sum-6 box-calls-1 box-calls-2 global-box-v-0 sum-100 array-calls-1 array-calls-2
// CHECKS: global-array-1
#include "../coverage-checks.h"
// ι (#298): the range expression is evaluated exactly once, before the first iteration, to
// initialize `auto&& __range` ([stmt.ranged]/1); a function returning a reference to a global
// container is called once, and a global array returned by reference is iterated in place
// (writes through the loop variable reach it).
// EXIT: 0
struct Box {
  int v[3];
  Box() {
    v[0] = 1;
    v[1] = 2;
    v[2] = 3;
  }
  int* begin() { return v; }
  int* end() { return v + 3; }
};

Box global_box;
int box_calls = 0;
Box& the_box() {
  ++box_calls;
  return global_box;
}

int global_array[4] = {10, 20, 30, 40};
int array_calls = 0;
int (&the_array())[4] {
  ++array_calls;
  return global_array;
}

using Coverage = ycxx_test::Checks<8>;

static int exercise(Coverage& checks) {
  int sum = 0;
  for (int x : the_box()) sum += x;
  checks.fail_if("sum-6", (sum != 6) ? true : false);
  checks.fail_if("box-calls-1", (box_calls != 1) ? true : false);

  for (int& x : the_box()) x += 1;
  checks.fail_if("box-calls-2", (box_calls != 2) ? true : false);
  checks.fail_if("global-box-v-0", (global_box.v[0] != 2 || global_box.v[2] != 4) ? true : false);

  sum = 0;
  for (int x : the_array()) sum += x;
  checks.fail_if("sum-100", (sum != 100) ? true : false);
  checks.fail_if("array-calls-1", (array_calls != 1) ? true : false);

  for (auto& x : the_array()) x = 0;
  checks.fail_if("array-calls-2", (array_calls != 2) ? true : false);
  checks.fail_if("global-array-1", (global_array[1] != 0 || global_array[3] != 0) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
