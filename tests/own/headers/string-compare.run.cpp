// CHECKS: a-value a-value-b v-size w-value a-result by-value a-value-0
#include "../coverage-checks.h"
// [string.cmp], [string.view.cons]: std::string compares with a string and a C string, and views
// itself as a std::string_view. libycxx builds `basic_string_view<C, T>(str)` through the string's
// conversion function, a direct-initialization (#1724 item 4).
// EXIT: 0
#include <string>
#include <string_view>

static int by_value(std::string s) { return static_cast<int>(s.size()); }
static int view_of(std::string_view s) { return static_cast<int>(s.size()); }

using Coverage = ycxx_test::Checks<7>;

static int exercise(Coverage& checks) {
  std::string a = "x";
  std::string b = "x";
  std::string c = "y";
  checks.fail_if("a-value", (!(a == "x") || a == "y") ? true : false);
  checks.fail_if("a-value-b", (!(a == b) || a == c || !(a != c)) ? true : false);
  std::string_view v = a;
  checks.fail_if("v-size", (v.size() != 1 || v[0] != 'x') ? true : false);
  std::string_view w(c);
  checks.fail_if("w-value", (w != "y") ? true : false);
  checks.fail_if("a-result", (!("x" == a)) ? true : false);
  checks.fail_if("by-value", (by_value("abcd") != 4 || view_of(a) != 1 || view_of("xy") != 2) ? true : false);
  checks.fail_if("a-value-0", ((a + "z") != "xz" || a.compare("x") != 0) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
