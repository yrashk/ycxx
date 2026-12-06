// CHECKS: v-size w-size
#include "../coverage-checks.h"
// [meta.unary.prop], [class.copy.assign]/9: the library asks __is_trivially_assignable about
// basic_string, whose assignment operators are user-provided, when a vector of strings is
// copied, assigned, inserted into and erased from.
#include <string>
#include <vector>

static_assert(!__is_trivially_assignable(std::string&, const std::string&));
static_assert(!__is_trivially_assignable(std::string&, std::string&&));

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  std::vector<std::string> v;
  v.push_back("a");
  v.push_back("bcd");
  std::vector<std::string> w = v;
  v = w;
  v.insert(v.begin(), std::string("xy"));
  v.erase(v.begin() + 1);
  checks.fail_if("v-size", (v.size() != 2 || v[0] != "xy" || v[1] != "bcd") ? true : false);
  w.assign(3, std::string("z"));
  const int final_status = w.size() == 3 && w[2] == "z" ? 0 : 2;
  checks.check("w-size", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
