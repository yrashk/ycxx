// #2392: a class operand reaches a built-in operator only through a conversion function that
// selects one candidate ([over.match.oper]/3.3, /11). Two conversion functions to different
// arithmetic types are indistinguishable ([over.ics.rank]/3.3), an explicit conversion function
// is not a candidate ([over.match.oper]/7), and `%` takes integral operands only ([over.built]/17).
struct X {
  operator int() const { return 1; }
  operator double() const { return 2.5; }
};
struct T {
  template <class U> operator U() const { return U(1); }
};
struct E {
  explicit operator int() const { return 1; }
};
struct D {
  operator double() const { return 1.0; }
};
int two_conversions() { return X() + 1; } //! error
int template_conversion() { return T() + 1; } //! error
bool explicit_conversion() { return E() == 1; } //! error
int floating_remainder() { return D() % 2; } //! error
