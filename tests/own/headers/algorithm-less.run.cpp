// #1893 [comparisons.less], [alg.min.max], [temp.deduct.general]/7
// The algorithms compare through std::less<void>, whose operator() has the trailing return
// `decltype(static_cast<T&&>(t) < static_cast<U&&>(u))`.
#include <algorithm>
#include <initializer_list>

int main() {
  if (std::max(3, 4) != 4 || std::min(3, 4) != 3) return 1;
  int a[] = {3, 9, 4};
  if (*std::max_element(a, a + 3) != 9 || *std::min_element(a, a + 3) != 3) return 2;
  std::initializer_list<int> l{3, 9, 4};
  if (std::max(l) != 9 || std::min(l) != 3) return 3;
  return 0;
}
