// CHECKS: ptr-kind-1 ptr-kind-2 ptr-kind-1-2 ptr-kind-1-3 ptr-kind-2-2 cptr-105 cptr-110 cptr-108
// CHECKS: pp-kind sum-xy first-7 first-9
#include "../coverage-checks.h"
// ζ f1 (#88): deduction from pointer parameters: T* from int* and from const int* (T = const
// int), from an array (array-to-pointer conversion), from a pointer to a struct; const T* from
// int* deduces T = int and adds the const by a qualification conversion; T** from int**
// ([temp.deduct.call], [temp.deduct.type]).
// EXIT: 0
int id(int*) { return 1; }
int id(const int*) { return 2; }
int id(int**) { return 3; }

struct Point {
  int x;
  int y;
};

template<class T>
int ptr_kind(T* p) { return id(p); }

template<class T>
int cptr(const T* p) {
  T copy = *p;
  copy = copy + 1;
  return id(&copy) * 100 + copy;
}

template<class T>
int pp_kind(T** p) {
  T* inner = *p;
  return id(inner);
}

template<class T>
int sum_xy(T* p) { return p->x + p->y; }

template<class T>
T first(T* begin) { return *begin; }

using Coverage = ycxx_test::Checks<12>;

static int exercise(Coverage& checks) {
  int i = 4;
  const int ci = 9;
  int arr[3] = {7, 8, 9};
  int* p = &i;
  int* const cp = &i;
  const int* pc = &ci;
  checks.fail_if("ptr-kind-1", (ptr_kind(&i) != 1) ? true : false);
  checks.fail_if("ptr-kind-2", (ptr_kind(&ci) != 2) ? true : false);
  checks.fail_if("ptr-kind-1-2", (ptr_kind(arr) != 1) ? true : false);
  checks.fail_if("ptr-kind-1-3", (ptr_kind(cp) != 1) ? true : false);
  checks.fail_if("ptr-kind-2-2", (ptr_kind(pc) != 2) ? true : false);
  checks.fail_if("cptr-105", (cptr(&i) != 105) ? true : false);
  checks.fail_if("cptr-110", (cptr(&ci) != 110) ? true : false);
  checks.fail_if("cptr-108", (cptr(arr) != 108) ? true : false);
  checks.fail_if("pp-kind", (pp_kind(&p) != 1) ? true : false);
  Point pt{3, 4};
  checks.fail_if("sum-xy", (sum_xy(&pt) != 7) ? true : false);
  checks.fail_if("first-7", (first(arr) != 7) ? true : false);
  checks.fail_if("first-9", (first(pc) != 9) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
