// #765, #2095: the first program that uses std::vector of a scalar type. Destroying its elements
// is a pseudo-destructor call through std::destroy_at ([expr.prim.id.dtor]).
// EXIT: 0
#include <vector>
int main() {
  std::vector<int> v;
  v.push_back(1);
  return v[0] - 1;
}
