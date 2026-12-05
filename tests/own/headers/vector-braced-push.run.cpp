// #1786: std::vector<P>::push_back({...}) copy-list-initializes the `P&&` parameter's temporary
// ([expr.call]/7, [over.ics.list]); `operator[]` and emplace_back still work beside it.
#include <vector>

struct P { int a; double b; };

int main() {
  std::vector<P> v;
  v.push_back({1, 2.0});
  v.push_back({});
  v.emplace_back(P{3, 4.0});
  if (v.size() != 3) return 1;
  if (v[0].a != 1 || v[0].b != 2.0) return 2;
  if (v[1].a != 0 || v[1].b != 0.0) return 3;
  if (v[2].a != 3 || v[2].b != 4.0) return 4;
  return 0;
}
