// CHECKS: int int-2 int-3 int-4
#include "../coverage-checks.h"
// [tuple.tuple]: tuples of zero to three elements are built, copied, assigned, compared for
// equality and read with get<> ([tuple.cnstr], [tuple.assign], [tuple.rel], [tuple.elem]).
// Instantiating them checks their constructors' braced-list constraint (#329), the requires-clauses
// of their defaulted assignments, which read a static constexpr member (#340), and `==`, which
// finds an element's hidden friend at the point of instantiation. tuple-gaps.run.cpp has the
// comparisons and elements that do not work yet.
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
struct Plain {
  int x;
};
bool operator==(const Plain& a, const Plain& b) { return a.x == b.x; }

static_assert(std::is_copy_assignable_v<std::tuple<int, double>>);
static_assert(std::is_copy_assignable_v<std::tuple<int, Counted>>);
static_assert(std::is_default_constructible_v<std::tuple<int, Counted>>);
static_assert(std::tuple_size_v<std::tuple<>> == 0);
static_assert(std::tuple_size_v<std::tuple<int, char, long>> == 3);
static_assert(std::is_same_v<std::tuple_element_t<1, std::tuple<int, char, long>>, char>);

int zero() {
  std::tuple<> a;
  std::tuple<> b = a;
  b = a;
  return a == b && !(a != b) ? 0 : 1;
}

int one() {
  std::tuple<int> a;
  if (std::get<0>(a) != 0) return 1;
  std::tuple<int> b(7);
  a = b;
  if (std::get<0>(a) != 7 || a != b) return 2;
  std::get<0>(b) = 9;
  if (a == b) return 3;
  std::tuple<Counted> c(5);
  std::tuple<Counted> d = c;  // copied
  if (std::get<0>(d).value != 105) return 4;
  d = c;  // assigned element-wise
  if (std::get<0>(d).value != 1005) return 5;
  std::get<0>(d).value = 5;
  if (!(c == d)) return 6;
  return 0;
}

int two() {
  std::tuple<int, Plain> a(1, Plain{2});
  std::tuple<int, Plain> b = a;
  if (std::get<0>(b) != 1 || std::get<1>(b).x != 2 || a != b) return 1;
  std::get<Plain>(b).x = 3;
  if (a == b || std::get<Plain>(a).x != 2) return 2;
  a = std::move(b);
  if (std::get<1>(a).x != 3) return 3;
  auto made = std::make_tuple(3, 4.5);
  if (std::get<int>(made) != 3 || std::get<double>(made) != 4.5) return 4;
  std::tuple<long, double> widened = made;
  if (std::get<0>(widened) != 3 || !(widened == made)) return 5;
  return 0;
}

int three() {
  std::tuple<int, char, Counted> a(1, 'b', 2);
  std::tuple<int, char, Counted> b = a;
  if (std::get<0>(b) != 1 || std::get<1>(b) != 'b' || std::get<2>(b).value != 102) return 1;
  b = a;
  if (std::get<2>(b).value != 1002) return 2;
  std::get<2>(b).value = 2;
  if (a != b) return 3;
  std::get<1>(b) = 'c';
  if (a == b) return 4;
  int x = 0;
  char y = 0;
  std::tie(x, y, std::ignore) = a;
  if (x != 1 || y != 'b') return 5;
  return 0;
}

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  if (int r = zero()) {
    checks.check("int", false);
    return 10 + r;
  }
  checks.check("int", true);
  if (int r = one()) {
    checks.check("int-2", false);
    return 20 + r;
  }
  checks.check("int-2", true);
  if (int r = two()) {
    checks.check("int-3", false);
    return 30 + r;
  }
  checks.check("int-3", true);
  if (int r = three()) {
    checks.check("int-4", false);
    return 40 + r;
  }
  checks.check("int-4", true);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
