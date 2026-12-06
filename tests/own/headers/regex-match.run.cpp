// CHECKS: std-regex-match-s m-size std-regex-match std-regex-search
#include "../coverage-checks.h"
// #740: std::regex_match and std::regex_search run. The engine creates temporaries with
// destructors in operands of `&&` (`!__x.__tail && !ends(__body, s, s).empty()`) and assigns
// captures from a conditional (`out[__g] = c ? __re_cap<_It>{…} : __re_cap<_It>{…}`).
// EXIT: 0
#include <regex>
#include <string>

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  const std::string s = "key=value42";
  std::smatch m;
  checks.fail_if("std-regex-match-s", (!std::regex_match(s, m, std::regex("([a-z]+)=([a-z]+)([0-9]*)"))) ? true : false);
  checks.fail_if("m-size", (m.size() != 4 || m[1].str() != "key" || m[2].str() != "value" || m[3].str() != "42") ? true : false);
  checks.fail_if("std-regex-match", (std::regex_match(std::string("abc"), std::regex("[0-9]+"))) ? true : false);
  std::smatch found;
  checks.fail_if("std-regex-search", (!std::regex_search(s, found, std::regex("[0-9]+")) || found.str() != "42") ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
