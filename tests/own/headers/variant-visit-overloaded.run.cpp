// #3761: `std::visit` with the "overloaded" visitor, a class that brings in each lambda's
// `operator()` with a using-declaration. A non-template alternative beats the generic lambda's
// specialization when their conversions tie ([over.match.best.general]/2.4, [namespace.udecl],
// [variant.visit]).
// EXIT: 0
// XFAIL: clang@darwin-arm64 the oracle links the SDK's libc++, older than its headers' (#3752)
// PARITY: #3752
#include <variant>

template <class... Ts> struct overloaded : Ts... { using Ts::operator()...; };

int main() {
  const auto visitor = overloaded{[](int) { return 1; }, [](double) { return 2; }, [](auto) { return 3; }};
  std::variant<int, double, long, char> v = 4;
  if (std::visit(visitor, v) != 1) return 1;
  v = 2.5;
  if (std::visit(visitor, v) != 2) return 2;
  v = 4L;
  if (std::visit(visitor, v) != 3) return 3;
  v = 'c';
  if (std::visit(visitor, v) != 3) return 4;
  return 0;
}
