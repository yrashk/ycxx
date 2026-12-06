// CHECKS: a-value p-first cx e0 total sum
#include "../coverage-checks.h"
// #285. Structured bindings over the library's tuple-like types ([dcl.struct.bind]/4, [pairs],
// [array]).
#include <array>
#include <utility>

template <class A, class B> constexpr bool same = false;
template <class A> constexpr bool same<A, A> = true;

std::pair<int, long> make(int a) { return {a, a + 1L}; }

template <class P> auto total(const P& p) {
  auto& [a, b] = p;
  return a + b;
}

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  auto [a, b] = make(3);
  static_assert(same<decltype(a), int> && same<decltype(b), long>);
  checks.fail_if("a-value", (a != 3 || b != 4) ? true : false);
  std::pair<int, int> p{5, 6};
  auto& [x, y] = p;
  x = 7;
  checks.fail_if("p-first", (p.first != 7 || &y != &p.second) ? true : false);
  const auto& [cx, cy] = p;
  static_assert(same<decltype(cx), const int>);
  checks.fail_if("cx", (cx + cy != 13) ? true : false);
  std::array<int, 3> arr{1, 2, 3};
  auto [e0, e1, e2] = arr;
  checks.fail_if("e0", (e0 + e1 + e2 != 6) ? true : false);
  checks.fail_if("total", (total(p) != 13 || total(std::pair<long, long>{2, 3}) != 5) ? true : false);
  std::pair<int, int> pairs[] = {{1, 2}, {3, 4}};
  int sum = 0;
  for (const auto& [k, v] : pairs) sum += k * v;
  checks.fail_if("sum", (sum != 14) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
