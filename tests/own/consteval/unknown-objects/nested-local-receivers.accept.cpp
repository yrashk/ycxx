// #2151 [expr.const]: nonvirtual calls can use the identity of a constexpr-unknown receiver.
struct Probe {
  int data = 9;
  constexpr bool valid() const { return true; }
  constexpr bool invalid() const { return false; }
  constexpr int constant() const { return 3; }
  constexpr int read() const { return data; }
};

constexpr int twice(int value) { return value * 2; }

void wrapped() {
  Probe first;
  Probe second;
  static_assert(first.valid());
  static_assert(!first.invalid());
  static_assert(first.constant() + 1 == 4);
  static_assert(!first.invalid() && twice(second.constant()) == 6);
  static_assert(true || first.read() == 9);
}
