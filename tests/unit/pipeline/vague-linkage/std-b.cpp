// The other unit of std-a.cpp.
#include <compare>
#include <string>

int a();
int main() {
  std::string s("xy");
  return a() + static_cast<int>(s.size()) + ((2.0 <=> 1.0) > 0) == 9 ? 0 : 1;
}
