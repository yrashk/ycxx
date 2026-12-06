// CHECKS: v-size v-0-a v-1-a v-2-a
#include "../coverage-checks.h"
// #1786: std::vector<P>::push_back({...}) copy-list-initializes the `P&&` parameter's temporary
// ([expr.call]/7, [over.ics.list]); `operator[]` and emplace_back still work beside it.
#include <vector>

struct P { int a; double b; };

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  std::vector<P> v;
  v.push_back({1, 2.0});
  v.push_back({});
  v.emplace_back(P{3, 4.0});
  if (checks.fail_if("v-size", (v.size() != 3) ? true : false))
    return 1;
  checks.fail_if("v-0-a", (v[0].a != 1 || v[0].b != 2.0) ? true : false);
  checks.fail_if("v-1-a", (v[1].a != 0 || v[1].b != 0.0) ? true : false);
  checks.fail_if("v-2-a", (v[2].a != 3 || v[2].b != 4.0) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
