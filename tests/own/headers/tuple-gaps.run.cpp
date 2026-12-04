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

int main() {
  std::tuple<int, char> a(1, 'b'), b(1, 'c');
  if (!(a < b) || !(b > a) || a >= b || (a <=> b) >= 0) return 1;
  std::pair<int, int> p(1, 2), q(1, 3);
  if (!(p < q)) return 2;
  std::tuple<int, std::string> s(1, "one");
  std::tuple<int, std::string> t = s;
  if (std::get<std::string>(t) != "one" || s != t) return 3;
  std::pair<int, std::string> u(1, "one");
  if (u.second != "one") return 4;
  return 0;
}
