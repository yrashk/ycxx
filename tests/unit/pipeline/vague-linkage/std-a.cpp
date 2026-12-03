// Two units that include the same standard headers link together (#1928, #2051); std-b.cpp has main.
#include <compare>
#include <string>

int a() {
  std::string s("abc");
  s += "de";
  return static_cast<int>(s.size()) + ((1 <=> 2) < 0);
}
