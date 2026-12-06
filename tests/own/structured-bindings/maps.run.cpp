// CHECKS: ok uok s-value
#include "../coverage-checks.h"
// #285. Range-for and insert results with structured bindings over map and unordered_map
// ([dcl.struct.bind]/4, [stmt.ranged]).
#include <map>
#include <unordered_map>

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  std::map<int, int> m{{1, 10}, {2, 20}};
  int s = 0;
  for (auto& [k, v] : m) {
    v += k;
    s += v;
  }
  auto [it, ok] = m.insert({3, 30});
  checks.fail_if("ok", (!ok || it->second != 30) ? true : false);
  std::unordered_map<int, int> u;
  u[4] = 40;
  u[5] = 50;
  for (const auto& [k, v] : u) s += k + v;
  auto [uit, uok] = u.insert({4, 1});
  checks.fail_if("uok", (uok || uit->second != 40) ? true : false);
  const int final_status = s == 33 + 99 ? 0 : 3;
  checks.check("s-value", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
