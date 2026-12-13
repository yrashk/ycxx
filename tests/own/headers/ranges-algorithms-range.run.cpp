// CHECKS: sort min-element distance find sort-greater tuple-compare
#include "../coverage-checks.h"
// #1269 [temp.alias]/2, [range.range], [alg.sort], [tuple.rel]
// The range overloads of the algorithm objects return `borrowed_iterator_t<R>`,
// `range_difference_t<R>` and so on: aliases of `decltype(ranges::begin(declval<R&>()))`. Each
// specialization's symbol writes the alias's `decltype` (Itanium C++ ABI §5.1.5.3), calling the
// customization point object by its variable's name. std::tuple's `operator<=>` returns an alias
// of the same shape.
#include <algorithm>
#include <iterator>
#include <tuple>
#include <vector>

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  std::vector<int> v{5, 3, 9, 1, 7};
  std::ranges::sort(v);
  checks.check("sort", v[0] == 1 && v[4] == 9);
  checks.check("min-element", *std::ranges::min_element(v) == 1);
  checks.check("distance", std::ranges::distance(v) == 5);
  checks.check("find", std::ranges::find(v, 7) - v.begin() == 3);
  std::ranges::sort(v, std::greater{});
  checks.check("sort-greater", v[0] == 9 && v[4] == 1);
  checks.check("tuple-compare", std::make_tuple(1, 2L) < std::make_tuple(1, 3L));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
