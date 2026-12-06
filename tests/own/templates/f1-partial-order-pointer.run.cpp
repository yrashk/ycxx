// CHECKS: f-result-1 f-result-2 f-result-2-2 f-result-3 f-result-3-2 f-result-2-3 f-result-2-4
// CHECKS: f-result-2-5 g-result-1 g-result-2 g-result-2-2
#include "../coverage-checks.h"
// ζ f1 (#88): partial ordering of function templates on pointer parameters: f(T*) is more
// specialized than f(T), f(const T*) than f(T*) for a pointer to const, f(T**) than f(T*); a
// better conversion sequence decides before partial ordering ([temp.over], [over.match.best],
// [temp.func.order], [temp.deduct.partial]).
// EXIT: 0
template<class T>
int f(T) { return 1; }
template<class T>
int f(T*) { return 2; }
template<class T>
int f(const T*) { return 3; }

template<class T>
int g(T*) { return 1; }
template<class T>
int g(T**) { return 2; }

struct S {
  int v;
};

using Coverage = ycxx_test::Checks<11>;

static int exercise(Coverage& checks) {
  int i = 0;
  const int ci = 0;
  int arr[3] = {1, 2, 3};
  int* p = &i;
  const int* cp = &ci;
  S s{1};
  checks.fail_if("f-result-1", (f(i) != 1) ? true : false);
  checks.fail_if("f-result-2", (f(&i) != 2) ? true : false);
  checks.fail_if("f-result-2-2", (f(p) != 2) ? true : false);
  checks.fail_if("f-result-3", (f(&ci) != 3) ? true : false);
  checks.fail_if("f-result-3-2", (f(cp) != 3) ? true : false);
  checks.fail_if("f-result-2-3", (f(arr) != 2) ? true : false);
  checks.fail_if("f-result-2-4", (f(&s) != 2) ? true : false);
  checks.fail_if("f-result-2-5", (f(&p) != 2) ? true : false);
  checks.fail_if("g-result-1", (g(p) != 1) ? true : false);
  checks.fail_if("g-result-2", (g(&p) != 2) ? true : false);
  checks.fail_if("g-result-2-2", (g(&cp) != 2) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
