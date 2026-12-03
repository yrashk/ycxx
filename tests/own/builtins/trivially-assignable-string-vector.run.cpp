// [meta.unary.prop], [class.copy.assign]/9: the library asks __is_trivially_assignable about
// basic_string, whose assignment operators are user-provided, when a vector of strings is
// copied, assigned, inserted into and erased from.
#include <string>
#include <vector>

static_assert(!__is_trivially_assignable(std::string&, const std::string&));
static_assert(!__is_trivially_assignable(std::string&, std::string&&));

int main() {
  std::vector<std::string> v;
  v.push_back("a");
  v.push_back("bcd");
  std::vector<std::string> w = v;
  v = w;
  v.insert(v.begin(), std::string("xy"));
  v.erase(v.begin() + 1);
  if (v.size() != 2 || v[0] != "xy" || v[1] != "bcd") return 1;
  w.assign(3, std::string("z"));
  return w.size() == 3 && w[2] == "z" ? 0 : 2;
}
