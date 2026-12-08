// STDOUT-CHECKS: plain-output substitution numeric-format formatting-specifiers
// libycxx's <format> and <print>: format strings checked at compile time ([format.fmt.string]/3)
// and formatted at run time. Needs explicit instantiation (#2394), deduction through
// `format_string<Args...>` (#2509, #2513, #2518) and constant locals of `std::formatter`
// (#2530).
// STDOUT: hello
// STDOUT: 2 y
// STDOUT: 3.5-c
// STDOUT: ***42|ff|str
#include <format>
#include <print>
#include <string>

int main() {
  std::println("hello");
  std::println("{} {}", 2, "y");
  std::print("{}-{}\n", 3.5, 'c');
  std::string s = std::format("{:*>5}|{:x}|{}", 42, 255, std::string("str"));
  std::println("{}", s);
  if (std::format("{} {}", 1, "x") != "1 x") return 1;
  if (std::format("none") != "none") return 2;
  return s == "***42|ff|str" ? 0 : 3;
}
