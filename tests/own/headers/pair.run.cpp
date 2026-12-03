// [pairs.pair]: a pair is built, copied, assigned, compared for equality and read with get<>
// ([pairs.spec], [pair.astuple]), converts to a pair of other types, and to a two-element tuple
// ([tuple.cnstr]). tuple-gaps.run.cpp has the comparisons and elements that do not work yet.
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

int main() {
  std::pair<int, Counted> a;
  if (a.first != 0 || a.second.value != 0) return 1;
  std::pair<int, Counted> b(1, 2);
  a = b;
  if (a.second.value != 1002 || std::get<0>(a) != 1 || std::get<Counted>(a).value != 1002) return 2;
  std::pair<int, Counted> c = b;
  if (c.second.value != 102) return 3;
  c.second.value = 2;
  if (!(b == c) || b != c) return 4;
  auto made = std::make_pair(2, 3.5);
  if (std::get<int>(made) != 2 || std::get<1>(made) != 3.5) return 5;
  std::pair<long, double> widened = made;
  if (widened.first != 2 || widened.second != 3.5) return 6;
  std::tuple<int, Counted> t = c;
  if (std::get<1>(t).value != 102) return 7;
  std::pair<int, double> x(1, 1.5), y(2, 2.5);
  std::swap(x, y);
  if (x.first != 2 || y.second != 1.5) return 8;
  return 0;
}
