// CHECKS: count sum sum-left forward-all nested first
#include "../coverage-checks.h"
// ζ p4 (#88): function templates with a type parameter pack and a function parameter pack:
// `sizeof...` of both, unary and binary folds, a pack expanded into a call's arguments and into
// a braced list, and nested expansions ([temp.variadic], [expr.prim.fold], [expr.sizeof]).
// EXIT: 0
template<class... Ts>
int count(Ts... xs) { return sizeof...(xs); }
template<class... Ts>
constexpr int types() { return sizeof...(Ts); }
template<class... Ts>
int sum(Ts... xs) { return (xs + ... + 0); }
template<class... Ts>
int sum_left(Ts... xs) { return (... + xs); }
int id(int x) { return x; }
template<class... Ts>
int forward_all(Ts... xs) { return sum(id(xs)...); }
template<class T> T twice(T x) { return x + x; }
template<class... Ts>
int nested(Ts... xs) { return sum(twice(xs)...); }
template<class... Ts>
int first(Ts... xs) { int a[] = {xs...}; return a[0]; }
static_assert(types<int, char, long>() == 3 && types<>() == 0);
using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  checks.fail_if("count", (count() != 0 || count(1, 2, 3) != 3) ? true : false);
  checks.fail_if("sum", (sum(1, 2, 3) != 6 || sum() != 0) ? true : false);
  checks.fail_if("sum-left", (sum_left(4, 5) != 9) ? true : false);
  checks.fail_if("forward-all", (forward_all(1, 2, 3, 4) != 10) ? true : false);
  checks.fail_if("nested", (nested(1, 2, 3) != 12) ? true : false);
  checks.fail_if("first", (first(7, 8) != 7) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
