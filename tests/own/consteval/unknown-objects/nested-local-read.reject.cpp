// #2151 [expr.const]: a member of a constexpr-unknown object needs a usable value when read.
// GCC also reports the read itself as an error inside the member function.
struct Probe {
  int data = 9;
  constexpr int read() const { return data; } //! error[gcc]
};

void wrapped() {
  Probe value;
  static_assert(value.read() + 1 == 10); //! error
}
