// CHECKS: a-result p-result std-get u-second
#include "../coverage-checks.h"
// [tuple.rel], [pairs.spec], [tuple.cnstr]: what tuple.run.cpp and pair.run.cpp leave out.
// - Relational comparison: `<=>`'s return type is an alias of a `decltype` of a call, which a
//   function template's signature cannot write yet (#1882).
// - std::string elements: comparing them constructs a basic_string_view from the string through
//   its conversion function, by direct-initialization (#1724, item 4).
// - A constexpr tuple: constant evaluation of its leaves (#25).
// XFAIL: ycxx relational tuple comparison (#1882), std::string elements (#1724), constexpr tuple (#25)
// EXIT: 0
#include <string>
#include <tuple>
#include <utility>

constexpr std::tuple<int, char> constant(4, 'x');
static_assert(std::get<0>(constant) == 4 && std::get<1>(constant) == 'x');

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  std::tuple<int, char> a(1, 'b'), b(1, 'c');
  checks.fail_if("a-result", (!(a < b) || !(b > a) || a >= b || (a <=> b) >= 0) ? true : false);
  std::pair<int, int> p(1, 2), q(1, 3);
  checks.fail_if("p-result", (!(p < q)) ? true : false);
  std::tuple<int, std::string> s(1, "one");
  std::tuple<int, std::string> t = s;
  checks.fail_if("std-get", (std::get<std::string>(t) != "one" || s != t) ? true : false);
  std::pair<int, std::string> u(1, "one");
  checks.fail_if("u-second", (u.second != "one") ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
