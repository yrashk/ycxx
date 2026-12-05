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

int main() {
  auto [a, b] = make(3);
  static_assert(same<decltype(a), int> && same<decltype(b), long>);
  if (a != 3 || b != 4) return 1;
  std::pair<int, int> p{5, 6};
  auto& [x, y] = p;
  x = 7;
  if (p.first != 7 || &y != &p.second) return 2;
  const auto& [cx, cy] = p;
  static_assert(same<decltype(cx), const int>);
  if (cx + cy != 13) return 3;
  std::array<int, 3> arr{1, 2, 3};
  auto [e0, e1, e2] = arr;
  if (e0 + e1 + e2 != 6) return 6;
  if (total(p) != 13 || total(std::pair<long, long>{2, 3}) != 5) return 7;
  std::pair<int, int> pairs[] = {{1, 2}, {3, 4}};
  int sum = 0;
  for (const auto& [k, v] : pairs) sum += k * v;
  if (sum != 14) return 8;
}
