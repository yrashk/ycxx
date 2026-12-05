// [map.overview], [map.access], [map.modifiers], [associative.reqmts]: a std::map is filled
// with try_emplace, emplace and operator[], searched with find, count, contains and lower_bound,
// walked in order and in reverse ([reverse.iterators]), copied, and erased by key and by iterator.
// insert takes a braced value_type ([over.ics.list]/7, #231). Its elements are destroyed with it.
// EXIT: 0
#include <map>

struct Counted {
  static int live;
  int v;
  Counted(int x = 0) : v(x) { ++live; }
  Counted(const Counted& o) : v(o.v) { ++live; }
  ~Counted() { --live; }
};
int Counted::live = 0;

int main() {
  std::map<int, int> m;
  m.try_emplace(1, 10);
  m[2] = 20;
  m[3] = 30;
  auto it = m.find(2);
  if (it == m.end() || it->second != 20 || m[1] != 10) return 1;
  int sum = 0;
  for (const auto& p : m) sum += p.first * p.second;
  if (sum != 140) return 2;
  m.erase(2);
  if (m.size() != 2 || m.find(2) != m.end()) return 3;
  m.erase(m.begin());
  if (m.size() != 1 || m.begin()->first != 3) return 4;
  {
    std::map<int, Counted> c;
    c.emplace(5, 50);
    c.emplace(4, 40);
    c.try_emplace(6, 60);
    c[7];
    const bool inserted = c.insert({8, Counted(80)}).second;
    const bool again = c.insert({8, Counted(81)}).second;
    if (!inserted || again || c.at(8).v != 80) return 11;
    c.erase(8);
    if (c.count(5) != 1 || !c.contains(4) || c.contains(9) || c[6].v != 60) return 5;
    auto lb = c.lower_bound(5);
    if (lb == c.end() || lb->first != 5 || lb->second.v != 50) return 6;
    std::map<int, Counted> copy = c;
    if (copy.size() != 4) return 7;
    int keys = 0;
    for (auto r = copy.rbegin(); r != copy.rend(); ++r) keys = keys * 10 + r->first;
    if (keys != 7654) return 8;
    copy.clear();
    if (!copy.empty() || c.size() != 4) return 9;
  }
  return Counted::live == 0 ? 0 : 10;
}
