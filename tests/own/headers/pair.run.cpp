// CHECKS: a-first a-second-value c-second-value b-value std-get-2 widened-first std-get-102
// CHECKS: x-first
#include "../coverage-checks.h"
// [pairs.pair]: a pair is built, copied, assigned, compared for equality and read with get<>
// ([pairs.spec], [pair.astuple]), converts to a pair of other types, and to a two-element tuple
// ([tuple.cnstr]). Relational comparison is #1882.
// EXIT: 0
#include <tuple>
#include <type_traits>
#include <utility>

struct Counted {
  int value = 0;
  Counted() = default;
  Counted(int v) : value(v) {}
  Counted(const Counted& o) : value(o.value + 100) {}
  Counted& operator=(const Counted& o) {
    value = o.value + 1000;
    return *this;
  }
  friend bool operator==(const Counted& a, const Counted& b) { return a.value == b.value; }
};

static_assert(std::tuple_size_v<std::pair<int, long>> == 2);
static_assert(std::is_same_v<std::tuple_element_t<0, std::pair<int, long>>, int>);

constexpr std::pair<int, char> constant(4, 'x');
static_assert(constant.first == 4 && std::get<1>(constant) == 'x');

using Coverage = ycxx_test::Checks<8>;

static int exercise(Coverage& checks) {
  std::pair<int, Counted> a;
  checks.fail_if("a-first", (a.first != 0 || a.second.value != 0) ? true : false);
  std::pair<int, Counted> b(1, 2);
  a = b;
  checks.fail_if("a-second-value", (a.second.value != 1002 || std::get<0>(a) != 1 || std::get<Counted>(a).value != 1002) ? true : false);
  std::pair<int, Counted> c = b;
  checks.fail_if("c-second-value", (c.second.value != 102) ? true : false);
  c.second.value = 2;
  checks.fail_if("b-value", (!(b == c) || b != c) ? true : false);
  auto made = std::make_pair(2, 3.5);
  checks.fail_if("std-get-2", (std::get<int>(made) != 2 || std::get<1>(made) != 3.5) ? true : false);
  std::pair<long, double> widened = made;
  checks.fail_if("widened-first", (widened.first != 2 || widened.second != 3.5) ? true : false);
  std::tuple<int, Counted> t = c;
  checks.fail_if("std-get-102", (std::get<1>(t).value != 102) ? true : false);
  std::pair<int, double> x(1, 1.5), y(2, 2.5);
  std::swap(x, y);
  checks.fail_if("x-first", (x.first != 2 || y.second != 1.5) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
