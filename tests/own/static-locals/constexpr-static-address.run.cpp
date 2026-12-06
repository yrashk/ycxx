// [expr.const], [stmt.dcl], [dcl.constinit] (#374).
// EXIT: 0
constexpr int read_usable_static() {
  static constexpr int stable = 7;
  constexpr auto pointer = &stable;
  return *pointer;
}
static_assert(read_usable_static() == 7);

int bump() {
  static int value = 1;
  constinit static int* saved = &value;
  constexpr int* direct = &(value);
  static_assert(direct == &value);
  return saved == direct ? ++*saved : -1;
}

int main() {
  return bump() != 2 || bump() != 3;
}
