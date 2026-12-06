// CHECKS: it sum m-size-2 m-size-1 inserted c-count lb copy-size keys copy-empty counted-live
#include "../coverage-checks.h"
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

using Coverage = ycxx_test::Checks<11>;

static int exercise(Coverage& checks) {
  std::map<int, int> m;
  m.try_emplace(1, 10);
  m[2] = 20;
  m[3] = 30;
  auto it = m.find(2);
  checks.fail_if("it", (it == m.end() || it->second != 20 || m[1] != 10) ? true : false);
  int sum = 0;
  for (const auto& p : m) sum += p.first * p.second;
  checks.fail_if("sum", (sum != 140) ? true : false);
  m.erase(2);
  checks.fail_if("m-size-2", (m.size() != 2 || m.find(2) != m.end()) ? true : false);
  m.erase(m.begin());
  checks.fail_if("m-size-1", (m.size() != 1 || m.begin()->first != 3) ? true : false);
  {
    std::map<int, Counted> c;
    c.emplace(5, 50);
    c.emplace(4, 40);
    c.try_emplace(6, 60);
    c[7];
    const bool inserted = c.insert({8, Counted(80)}).second;
    const bool again = c.insert({8, Counted(81)}).second;
    checks.fail_if("inserted", (!inserted || again || c.at(8).v != 80) ? true : false);
    c.erase(8);
    checks.fail_if("c-count", (c.count(5) != 1 || !c.contains(4) || c.contains(9) || c[6].v != 60) ? true : false);
    auto lb = c.lower_bound(5);
    checks.fail_if("lb", (lb == c.end() || lb->first != 5 || lb->second.v != 50) ? true : false);
    std::map<int, Counted> copy = c;
    checks.fail_if("copy-size", (copy.size() != 4) ? true : false);
    int keys = 0;
    for (auto r = copy.rbegin(); r != copy.rend(); ++r) keys = keys * 10 + r->first;
    checks.fail_if("keys", (keys != 7654) ? true : false);
    copy.clear();
    checks.fail_if("copy-empty", (!copy.empty() || c.size() != 4) ? true : false);
  }
  const int final_status = Counted::live == 0 ? 0 : 10;
  checks.check("counted-live", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
