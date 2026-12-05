// #2564: swapping a std::expected holding a value with one holding an error
// (expected::__swap_value_with_error, [expected.object.swap]).
// EXIT: 0
#include <expected>

int main() {
  std::expected<int, long> a = 5;
  std::expected<int, long> b = std::unexpected(7L);
  a.swap(b);
  if (a.has_value() || a.error() != 7 || !b.has_value() || *b != 5) return 1;
  swap(a, b);
  return a.has_value() && *a == 5 && b.error() == 7 ? 0 : 2;
}
