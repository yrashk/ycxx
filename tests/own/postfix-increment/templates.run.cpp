// CHECKS: class-template dependent-operand iterator-loop constexpr
#include "../coverage-checks.h"
// #3215: postfix operators of class template specializations and of operands whose type is
// dependent are selected when the expression is instantiated ([over.inc]/1,
// [temp.dep.candidate]), including in a constant expression ([expr.const]).
// EXIT: 0

template <class T> struct Ptr {
  T* p;
  Ptr operator++(int) { Ptr old = *this; ++p; return old; }
  Ptr& operator++() { ++p; return *this; }
  T& operator*() const { return *p; }
  bool operator!=(const Ptr& o) const { return p != o.p; }
};

template <class It> int sum(It first, It last) {
  int s = 0;
  while (first != last) s += *first++;
  return s;
}

template <class T> T bump(T x) {
  x++;
  return x;
}

struct Counter {
  int n = 0;
  constexpr Counter operator++(int) { Counter old = *this; ++n; return old; }
};
constexpr int counted() {
  Counter c;
  c++;
  c++;
  return c.n;
}
static_assert(counted() == 2);

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  int a[] = {1, 2, 3, 4};
  Ptr<int> it{a};
  Ptr<int> was = it++;
  checks.fail_if("class-template", (*was != 1 || *it != 2) ? true : false);
  checks.fail_if("dependent-operand", (*bump(Ptr<int>{a}) != 2 || bump(5) != 6) ? true : false);
  checks.fail_if("iterator-loop", (sum(Ptr<int>{a}, Ptr<int>{a + 4}) != 10) ? true : false);
  checks.fail_if("constexpr", (counted() != 2) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
