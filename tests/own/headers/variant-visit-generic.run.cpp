// #3742: `std::visit` with a generic-lambda visitor. libycxx's dispatch names the alternative
// with `__var_unchecked_get<i>(v)`, `i` a `std::integral_constant` parameter of a generic
// lambda: a converted constant expression through its conversion function
// ([temp.arg.nontype]/1, [expr.const]/12, [variant.visit]).
// EXIT: 0
// XFAIL: clang@darwin-arm64 the oracle links the SDK's libc++, older than its headers' (#3752)
// PARITY: #3752
#include <variant>

int main() {
  std::variant<int, double> v = 2.5;
  if (std::visit([](auto x) -> int { return int(x * 2); }, v) != 5) return 1;
  v = 7;
  if (std::visit([](auto x) { return sizeof(x); }, v) != sizeof(int)) return 2;
  std::variant<int, long, char> w = 'a';
  if (std::visit([](auto x) -> long { return x; }, w) != 'a') return 3;
  return 0;
}
