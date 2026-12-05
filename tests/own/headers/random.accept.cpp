// #295: <random> compiles: each distribution's nested `param_type` defaults `operator==` as a
// hidden friend in a class template ([class.compare.default]), which each specialization
// completes for itself.
#include <random>

int roll(std::mt19937& g) { return std::uniform_int_distribution<int>(1, 6)(g); }
bool same(const std::uniform_int_distribution<int>& a, const std::uniform_int_distribution<int>& b) {
  return a.param() == b.param();
}
