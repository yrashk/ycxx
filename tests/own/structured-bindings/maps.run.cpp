// #285. Range-for and insert results with structured bindings over map and unordered_map
// ([dcl.struct.bind]/4, [stmt.ranged]).
// XFAIL: ycxx <map> and <unordered_map> need anonymous union members (#203), member using-declarations of base types (#1425) and the destructibility traits (#218)
#include <map>
#include <unordered_map>

int main() {
  std::map<int, int> m{{1, 10}, {2, 20}};
  int s = 0;
  for (auto& [k, v] : m) {
    v += k;
    s += v;
  }
  auto [it, ok] = m.insert({3, 30});
  if (!ok || it->second != 30) return 1;
  std::unordered_map<int, int> u;
  u[4] = 40;
  u[5] = 50;
  for (const auto& [k, v] : u) s += k + v;
  auto [uit, uok] = u.insert({4, 1});
  if (uok || uit->second != 40) return 2;
  return s == 33 + 99 ? 0 : 3;
}
