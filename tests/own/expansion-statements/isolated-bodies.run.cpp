// [stmt.expand]/6. Each expanded body owns its own static local.
// XFAIL: ycxx expansion statements are unsupported (#325).
int main() {
  int* address[2]{};
  template for (constexpr int value : {0, 1}) {
    static int slot = value;
    address[value] = &slot;
  }
  if (!address[0] || !address[1]) return 1;
  return address[0] == address[1] || *address[0] != 0 || *address[1] != 1;
}
