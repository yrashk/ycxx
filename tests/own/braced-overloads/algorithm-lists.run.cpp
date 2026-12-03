// [alg.min.max]: std::max and std::min take a std::initializer_list<T> by value, deducing T
// from the braced list ([temp.deduct.call]/1, #231).
// XFAIL: ycxx the comparator std::less<void> has a trailing decltype that stays Dependent (#1893)
#include <algorithm>

int main() {
  if (std::max({3, 9, 4}) != 9) return 1;
  if (std::min({3, 9, 4}) != 3) return 2;
  if (std::max({2.5, 1.5}) != 2.5) return 3;
  if (std::min({'q', 'b', 'x'}) != 'b') return 4;
  return 0;
}
