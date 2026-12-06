// [stmt.expand]/6. A constexpr member range supplies integral template arguments.
// XFAIL: clang Clang 23 does not support iterating expansion statements.
// XFAIL: ycxx Constant-evaluated iterator ranges need iterating expansion support (#325).
struct Range {
  const int* first;
  const int* last;
  constexpr const int* begin() const { return first; }
  constexpr const int* end() const { return last; }
};
constexpr int values[] = {1, 2, 3};
template<int Value> constexpr int digit() { return Value; }
constexpr int make_digits() {
  int digits = 0;
  template for (constexpr int value : Range{values, values + 3}) {
    digits = 10 * digits + digit<value>();
  }
  return digits;
}
static_assert(make_digits() == 123);
int main() { return make_digits() != 123; }
