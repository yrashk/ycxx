// CHECKS: r-next q-next alive-2 alive-negative-10
#include "../../coverage-checks.h"
// #1153 [temp.mem.func]: virtual members of a class template defined outside it. Such a template
// has no key function: each specialization's table is emitted where it is used.
// EXIT: 0

int alive = 0;

template <class T, int N>
struct Counter {
  Counter();
  virtual ~Counter();
  virtual T next(T step);
  virtual int limit() const noexcept;
  T value;
};

template <class T, int N> Counter<T, N>::Counter() : value(T(N)) { ++alive; }
template <class T, int N> Counter<T, N>::~Counter() { --alive; }
template <class T, int N> T Counter<T, N>::next(T step) { return value += step * T(limit()); }
template <class T, int N> int Counter<T, N>::limit() const noexcept { return N; }

struct Doubled : Counter<long, 3> {
  ~Doubled() override { alive -= 10; }
  int limit() const noexcept override { return 6; }
};

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  {
    Counter<int, 5> c;
    Counter<int, 5>& r = c;
    checks.fail_if("r-next", (r.next(2) != 15) ? true : false);
    Doubled d;
    Counter<long, 3>& q = d;
    checks.fail_if("q-next", (q.next(1) != 9) ? true : false);
    checks.fail_if("alive-2", (alive != 2) ? true : false);
  }
  const int final_status = alive == -10 ? 0 : 4;
  checks.check("alive-negative-10", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
