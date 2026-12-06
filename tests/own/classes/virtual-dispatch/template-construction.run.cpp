// CHECKS: order sum-107 sum-7 sum-107-2 sum-9
#include "../../coverage-checks.h"
// #1153 [class.cdtor], [class.base.init]: the table in force during construction and destruction
// of class template specializations, their implicit special members, and members of their type.
// EXIT: 0

int order = 0;
void note(int d) { order = order * 10 + d; }

template <class T> struct First {
  First() { note(kind()); }
  virtual ~First() { note(kind()); }
  virtual int kind() { return 1; }
};

template <class T> struct Second : First<T> {
  Second() { note(this->kind()); }
  ~Second() { note(this->kind()); }
  int kind() override { return 2; }
};

template <class T> struct Value {
  int a = 4;
  T b{};
  virtual int sum() { return a + int(b); }
};

struct Plain : Value<int> {
  int sum() override { return 100 + Value<int>::sum(); }
};

template <class T> struct Wrap {
  Value<T> inner;
  int n;
};

int sum(Value<int>& v) { return v.sum(); }

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  { Second<char> s; }
  checks.fail_if("order", (order != 1221) ? true : false);
  Plain p;
  p.b = 3;
  checks.fail_if("sum-107", (sum(p) != 107) ? true : false);
  Value<int> sliced = p;
  checks.fail_if("sum-7", (sum(sliced) != 7) ? true : false);
  Plain q = p;
  checks.fail_if("sum-107-2", (sum(q) != 107) ? true : false);
  Wrap<int> w{};
  w.inner.b = 5;
  Wrap<int> copy = w;
  const int final_status = sum(copy.inner) == 9 && copy.n == 0 ? 0 : 5;
  checks.check("sum-9", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
