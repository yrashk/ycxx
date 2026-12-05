// #2151 [expr.const]: a member of a constexpr-unknown object needs a usable value when read.
struct Probe {
  int data = 9;
  constexpr int read() const { return data; }
};

void wrapped() {
  Probe value;
  static_assert(value.read() + 1 == 10); //! error
}
