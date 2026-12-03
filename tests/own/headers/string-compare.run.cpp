// [string.cmp], [string.view.cons]: std::string compares with a string and a C string, and views
// itself as a std::string_view. libycxx builds `basic_string_view<C, T>(str)` through the string's
// conversion function, a direct-initialization (#1724 item 4).
// EXIT: 0
#include <string>
#include <string_view>

int main() {
  std::string a = "x";
  std::string b = "x";
  std::string c = "y";
  if (!(a == "x") || a == "y") return 1;
  if (!(a == b) || a == c || !(a != c)) return 2;
  std::string_view v = a;
  if (v.size() != 1 || v[0] != 'x') return 3;
  std::string_view w(c);
  if (w != "y") return 4;
  if (!("x" == a)) return 5;
  return 0;
}
