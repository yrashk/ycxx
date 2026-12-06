// CHECKS: wrap-result-int wrap-result-int-2
#include "../coverage-checks.h"
// [temp.friend], [temp.constr.decl]/3: a friend function template a class template defines may
// have a trailing requires-clause naming its own and the class template's parameters; it is part
// of the template's associated constraints, checked at deduction ([temp.deduct.general]/5).
template <class T> concept small = sizeof(T) <= 4;

template <class I>
struct Wrap {
  I cur;
  template <class J>
  friend constexpr bool operator<(const J& x, const Wrap& y) requires small<J> && small<I> { return x < y.cur; }
  template <class J>
  friend constexpr int pick(const J&, const Wrap&) requires small<J> { return 1; }
  template <class J>
  friend constexpr int pick(const J&, const Wrap&) { return 2; }
};

template <class T, class U> concept less = requires(T t, U u) { t < u; };
static_assert(less<int, Wrap<int>>);
static_assert(!less<long long, Wrap<int>>);
static_assert(!less<int, Wrap<long long>>);
static_assert(pick(1, Wrap<int>{}) == 1 && pick(1LL, Wrap<int>{}) == 2);

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) { checks.check("wrap-result-int", bool((3 < Wrap<int>{5})));
  checks.check("wrap-result-int-2", bool(!(7 < Wrap<int>{5})));
  return 0; }

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
