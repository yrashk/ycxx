// CHECKS: postfix-walk postfix-dec reverse-postfix range-concept iterator-concepts
#include "../coverage-checks.h"
// #3215: std::vector's iterators advance with postfix `++` and `--` ([over.inc]/1), so they model
// the iterator concepts and a vector is a range ([iterator.concept.winc], [range.range]).
// EXIT: 0
#include <iterator>
#include <ranges>
#include <vector>

static_assert(std::input_or_output_iterator<std::vector<int>::iterator>);
static_assert(std::random_access_iterator<std::vector<int>::iterator>);
static_assert(std::ranges::range<std::vector<int>>);
static_assert(std::ranges::random_access_range<const std::vector<int>>);

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  std::vector<int> v{1, 2, 3, 4};
  int s = 0;
  for (auto it = v.begin(); it != v.end();) s += *it++;
  checks.fail_if("postfix-walk", (s != 10) ? true : false);
  auto e = v.end();
  e--;
  auto was = e--;
  checks.fail_if("postfix-dec", (*was != 4 || *e != 3) ? true : false);
  int r = 0;
  for (auto it = v.rbegin(); it != v.rend(); it++) r = r * 10 + *it;
  checks.fail_if("reverse-postfix", (r != 4321) ? true : false);
  checks.fail_if("range-concept", (!std::ranges::range<std::vector<int>> || std::ranges::end(v) - std::ranges::begin(v) != 4) ? true : false);
  checks.fail_if("iterator-concepts", (!std::random_access_iterator<std::vector<int>::const_iterator>) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
