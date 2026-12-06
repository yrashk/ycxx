// CHECKS: ref-kind-1 ref-kind-2 ref-kind-4 ref-kind-3 i-value-10 arr-1 i-value-1 p-value pr-a
#include "../coverage-checks.h"
// ζ f1 (#88): deduction for a parameter of type T&: T = int from an int lvalue, T = const int
// from a const int lvalue, T = int[3] from an array (no decay), T = int* from a pointer; the
// reference refers to the caller's object ([temp.deduct.call], [temp.deduct.type]).
// EXIT: 0
int id(int*) { return 1; }
int id(const int*) { return 2; }
int id(int**) { return 3; }
int id(int (*)[3]) { return 4; }

struct Pair {
  int a;
  int b;
};

template<class T>
int ref_kind(T& r) { return id(&r); }

template<class T>
void twice(T& r) { r = r * 2; }

template<class T>
void swap_vals(T& a, T& b) {
  T t = a;
  a = b;
  b = t;
}

template<class T>
void reset(T& p) {
  p.a = 0;
  p.b = 0;
}

using Coverage = ycxx_test::Checks<9>;

static int exercise(Coverage& checks) {
  int i = 5;
  const int ci = 6;
  int arr[3] = {1, 2, 3};
  int* p = &i;
  checks.fail_if("ref-kind-1", (ref_kind(i) != 1) ? true : false);
  checks.fail_if("ref-kind-2", (ref_kind(ci) != 2) ? true : false);
  checks.fail_if("ref-kind-4", (ref_kind(arr) != 4) ? true : false);
  checks.fail_if("ref-kind-3", (ref_kind(p) != 3) ? true : false);
  twice(i);
  checks.fail_if("i-value-10", (i != 10) ? true : false);
  twice(arr[1]);
  checks.fail_if("arr-1", (arr[1] != 4) ? true : false);
  int j = 1;
  swap_vals(i, j);
  checks.fail_if("i-value-1", (i != 1 || j != 10) ? true : false);
  int* q = &j;
  swap_vals(p, q);
  checks.fail_if("p-value", (p != &j || q != &i) ? true : false);
  Pair pr{4, 5};
  reset(pr);
  checks.fail_if("pr-a", (pr.a != 0 || pr.b != 0) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
