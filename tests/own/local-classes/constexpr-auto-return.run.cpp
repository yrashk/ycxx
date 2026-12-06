// CHECKS: q-sum r-first t-x
#include "../coverage-checks.h"
// Local classes (#117), spec-only: a constexpr function with a deduced return type returns an object
// of its local class; callers name the type through auto and decltype and use it in constant
// expressions ([dcl.spec.auto], [dcl.constexpr], [class.local]).
constexpr auto make_pair(int a, int b) {
  struct Pair {
    int first;
    int second;
    constexpr int sum() const { return first + second; }
  };
  return Pair{a, b};
}

consteval auto make_triple() {
  struct Triple { int x, y, z; };
  return Triple{1, 2, 3};
}

using PairT = decltype(make_pair(0, 0));

constexpr auto p = make_pair(3, 4);
static_assert(p.sum() == 7);
static_assert(make_triple().z == 3);
static_assert(sizeof(PairT) == 2 * sizeof(int));

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  PairT q{10, 20};
  checks.fail_if("q-sum", (q.sum() != 30) ? true : false);
  auto r = make_pair(1, 1);
  r = q;
  checks.fail_if("r-first", (r.first != 10) ? true : false);
  constexpr auto t = make_triple();
  checks.fail_if("t-x", (t.x + t.y + t.z != 6) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
