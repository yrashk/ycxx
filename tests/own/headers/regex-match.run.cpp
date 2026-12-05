// #740: std::regex_match and std::regex_search run. The engine creates temporaries with
// destructors in operands of `&&` (`!__x.__tail && !ends(__body, s, s).empty()`) and assigns
// captures from a conditional (`out[__g] = c ? __re_cap<_It>{…} : __re_cap<_It>{…}`).
// EXIT: 0
#include <regex>
#include <string>

int main() {
  const std::string s = "key=value42";
  std::smatch m;
  if (!std::regex_match(s, m, std::regex("([a-z]+)=([a-z]+)([0-9]*)"))) return 1;
  if (m.size() != 4 || m[1].str() != "key" || m[2].str() != "value" || m[3].str() != "42") return 2;
  if (std::regex_match(std::string("abc"), std::regex("[0-9]+"))) return 3;
  std::smatch found;
  if (!std::regex_search(s, found, std::regex("[0-9]+")) || found.str() != "42") return 4;
  return 0;
}
