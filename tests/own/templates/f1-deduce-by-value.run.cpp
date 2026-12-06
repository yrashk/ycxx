// CHECKS: kind-1 kind-1-2 kind-1-3 kind-3 kind-4 kind-3-2 kind-4-2 kind-5 kind-6 kind-7 bump-5 ci
// CHECKS: bump-2
#include "../coverage-checks.h"
// ζ f1 (#88): deduction for a parameter of type T taken by value: top-level cv-qualifiers of
// the argument are dropped, an array argument decays to a pointer, the parameter is a modifiable
// copy ([temp.deduct.call]). The deduced type is observed through overloads on a pointer to it.
// EXIT: 0
int id(int*) { return 1; }
int id(const int*) { return 2; }
int id(int**) { return 3; }
int id(const int**) { return 4; }
int id(char*) { return 5; }
int id(long*) { return 6; }
int id(bool*) { return 7; }

template<class T>
int kind(T x) { return id(&x); }

template<class T>
T bump(T x) {
  x = x + 1;
  return x;
}

using Coverage = ycxx_test::Checks<13>;

static int exercise(Coverage& checks) {
  int i = 1;
  const int ci = 4;
  int arr[3] = {1, 2, 3};
  const int carr[2] = {5, 6};
  int* const cp = &i;
  checks.fail_if("kind-1", (kind(i) != 1) ? true : false);
  checks.fail_if("kind-1-2", (kind(ci) != 1) ? true : false);
  checks.fail_if("kind-1-3", (kind(42) != 1) ? true : false);
  checks.fail_if("kind-3", (kind(arr) != 3) ? true : false);
  checks.fail_if("kind-4", (kind(carr) != 4) ? true : false);
  checks.fail_if("kind-3-2", (kind(cp) != 3) ? true : false);
  checks.fail_if("kind-4-2", (kind(&ci) != 4) ? true : false);
  checks.fail_if("kind-5", (kind('c') != 5) ? true : false);
  checks.fail_if("kind-6", (kind(5L) != 6) ? true : false);
  checks.fail_if("kind-7", (kind(true) != 7) ? true : false);
  checks.fail_if("bump-5", (bump(ci) != 5) ? true : false);
  checks.fail_if("ci", (ci != 4) ? true : false);
  checks.fail_if("bump-2", (bump(i) != 2 || i != 1) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
