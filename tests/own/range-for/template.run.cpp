// CHECKS: sum-10 sum-300 sum-7 a4-3 last-r last-200 arr-total sum-36
#include "../coverage-checks.h"
// ι (#298): range-based for inside function templates: the range's type is dependent, so the
// array or class form of begin/end is chosen per specialization ([stmt.ranged]/1,
// [temp.dep.expr]); one template instantiated for two array types and a class, another whose loop
// variable's type is a template parameter, and a class template with a range-for in a member.
// EXIT: 0
template <class R>
int sum(R& r) {
  int s = 0;
  for (auto x : r) s += x;
  return s;
}

template <class R>
void scale(R& r, int k) {
  for (auto& x : r) x *= k;
}

template <class T, int N>
T last(const T (&a)[N]) {
  T result = T();
  for (T x : a) result = x;
  return result;
}

struct Digits {
  int d[3];
  Digits() {
    d[0] = 1;
    d[1] = 2;
    d[2] = 4;
  }
  int* begin() { return d; }
  int* end() { return d + 3; }
};

template <class T, int N>
struct Array {
  T data[N];
  T* begin() { return data; }
  T* end() { return data + N; }
  T total() {
    T t = T();
    for (const T& x : *this) t += x;
    return t;
  }
};

using Coverage = ycxx_test::Checks<8>;

static int exercise(Coverage& checks) {
  int a4[4] = {1, 2, 3, 4};
  long a2[2] = {100, 200};
  Digits dg;
  checks.fail_if("sum-10", (sum(a4) != 10) ? true : false);
  checks.fail_if("sum-300", (sum(a2) != 300) ? true : false);
  checks.fail_if("sum-7", (sum(dg) != 7) ? true : false);

  scale(a4, 3);
  scale(dg, 10);
  checks.fail_if("a4-3", (a4[3] != 12 || dg.d[2] != 40) ? true : false);

  char cs[3] = {'p', 'q', 'r'};
  checks.fail_if("last-r", (last(cs) != 'r') ? true : false);
  checks.fail_if("last-200", (last(a2) != 200) ? true : false);

  Array<int, 3> arr;
  arr.data[0] = 5;
  arr.data[1] = 6;
  arr.data[2] = 7;
  checks.fail_if("arr-total", (arr.total() != 18) ? true : false);
  scale(arr, 2);
  checks.fail_if("sum-36", (sum(arr) != 36) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
