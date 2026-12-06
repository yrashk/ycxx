// CHECKS: count-5 count-1 end-of-a end-of-4 cells count-3 cs-0 sum-15 sum-10
#include "../coverage-checks.h"
// ζ f1 (#88): non-type template parameters deduced from array bounds through a reference to
// array, one and two dimensions, with the element type deduced too, and used in the body
// ([temp.deduct.type], [temp.deduct.call]).
// EXIT: 0
template<int N>
int count(int (&)[N]) { return N; }

template<class T, int N>
T* end_of(T (&a)[N]) { return a + N; }

template<int R, int C>
int cells(int (&)[R][C]) { return R * 100 + C; }

template<class T, int N>
void fill(T (&a)[N], T v) {
  for (int i = 0; i < N; ++i) a[i] = v;
}

template<int N>
int sum(const int (&a)[N]) {
  int s = 0;
  for (int i = 0; i < N; ++i) s += a[i];
  return s;
}

using Coverage = ycxx_test::Checks<9>;

static int exercise(Coverage& checks) {
  int a[5] = {1, 2, 3, 4, 5};
  int b[1] = {9};
  int grid[2][3] = {{1, 2, 3}, {4, 5, 6}};
  char cs[4] = {'a', 'b', 'c', 'd'};
  checks.fail_if("count-5", (count(a) != 5) ? true : false);
  checks.fail_if("count-1", (count(b) != 1) ? true : false);
  checks.fail_if("end-of-a", (end_of(a) != a + 5) ? true : false);
  checks.fail_if("end-of-4", (end_of(cs) - cs != 4) ? true : false);
  checks.fail_if("cells", (cells(grid) != 203) ? true : false);
  checks.fail_if("count-3", (count(grid[1]) != 3) ? true : false);
  fill(cs, 'z');
  checks.fail_if("cs-0", (cs[0] != 'z' || cs[3] != 'z') ? true : false);
  checks.fail_if("sum-15", (sum(a) != 15) ? true : false);
  fill(a, 2);
  checks.fail_if("sum-10", (sum(a) != 10) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
