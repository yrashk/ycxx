// CHECKS: take count-3 count-ref sum first pick which count-2 scalar
#include "../coverage-checks.h"
// [temp.deduct.call]/1: a braced-init-list argument is a non-deduced context, except that a
// std::initializer_list<P'> parameter deduces P' from each element. The specialization then
// converts the list as a non-template would ([over.ics.list]/5, /9, /10) (#329, #231).
#include <initializer_list>

template <class T> int take(const T&) { return 1; }
// libycxx's <tuple> asks this in a constraint (core/tuple.hpp).
template <class T> concept implicit_default = requires { take<T>({}); };
struct Plain { int v; };
struct Explicit { explicit Explicit() {} };
struct NoDefault { NoDefault(int) {} };
static_assert(implicit_default<int>);
static_assert(implicit_default<Plain>);
static_assert(!implicit_default<Explicit>);
static_assert(!implicit_default<NoDefault>);

template <class T> int count(std::initializer_list<T> l) { return int(l.size()); }
template <class T> int count_ref(const std::initializer_list<T>& l) { return 10 * int(l.size()); }
template <class T> T sum(std::initializer_list<T> l) {
  T s{};
  for (T x : l) s += x;
  return s;
}
template <class T> T first(T, std::initializer_list<T> l) { return *l.begin(); }
template <class T> int pick(T) { return 1; }
int pick(std::initializer_list<int>) { return 2; }
template <class T> int which(std::initializer_list<T>) { return 1; }
int which(long) { return 2; }
int scalar(const int& r) { return r; }
int scalar(long, long) { return -1; }

using Coverage = ycxx_test::Checks<9>;

static int exercise(Coverage& checks) {
  checks.fail_if("take", (take<int>({}) != 1 || take<Plain>({}) != 1 || take<int>({3}) != 1) ? true : false);
  checks.fail_if("count-3", (count({1, 2, 3}) != 3) ? true : false);
  checks.fail_if("count-ref", (count_ref({'a', 'b'}) != 20) ? true : false);
  checks.fail_if("sum", (sum({1.5, 2.5}) != 4.0) ? true : false);
  checks.fail_if("first", (first(1, {2}) != 2) ? true : false);
  checks.fail_if("pick", (pick({1, 2}) != 2) ? true : false);
  checks.fail_if("which", (which({1}) != 1) ? true : false);
  checks.fail_if("count-2", (count<long>({1, 2}) != 2) ? true : false);
  checks.fail_if("scalar", (scalar({}) != 0 || scalar({4}) != 4) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
