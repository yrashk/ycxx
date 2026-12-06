// CHECKS: v-size v-0-0 total
#include "../coverage-checks.h"
// #2129, #2095: std::vector<std::string>. push_back of a literal binds `T&&` to the string the
// literal converts to ([dcl.init.ref]/5.4.1); push_back of an lvalue copies, of an xvalue moves.
// The strings are checked by size and characters: comparing them needs #2105.
// EXIT: 0
#include <string>
#include <utility>
#include <vector>
using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  std::vector<std::string> v;
  v.push_back("hello");
  std::string world = "world";
  v.push_back(world);
  std::string moved = "moved";
  v.push_back(std::move(moved));
  v.emplace_back("emplaced");
  v.emplace_back(3, 'x');
  if (checks.fail_if("v-size", (v.size() != 5 || world.size() != 5 || world[0] != 'w') ? true : false))
    return 1;
  checks.fail_if("v-0-0", (v[0][0] != 'h' || v[1][4] != 'd' || v[2][0] != 'm' || v[3][7] != 'd' || v[4][2] != 'x') ? true : false);
  std::size_t total = 0;
  for (const std::string& s : v) total += s.size();
  const int final_status = total == 5 + 5 + 5 + 8 + 3 ? 0 : 3;
  checks.check("total", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
