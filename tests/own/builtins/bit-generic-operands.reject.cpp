// Invalid operands and arguments of the GNU type-generic bit counts: the counted operand is an
// unsigned integer, not a signed one, bool, enumeration, class, pointer or floating value; the
// fallback is an `int` after integral promotion; `ctzg` and `clzg` take one or two arguments,
// `popcountg` one. `ffsg` counts a signed integer. Clang also counts a bool and an unscoped
// enumeration.
enum Fixed : unsigned { fixed };
struct Convertible {
  operator unsigned() const { return 1; }
  operator int() const { return 1; }
};

int operands(int i, signed char c, wchar_t wc, bool b, Fixed e, Convertible s, unsigned* p, double f) {
  int n = 0;
  n += __builtin_ctzg(i); //! error
  n += __builtin_clzg(c); //! error
  n += __builtin_popcountg(wc); //! error
  n += __builtin_ctzg(b); //! error[gcc] //! error[ycxx]
  n += __builtin_clzg(e); //! error[gcc] //! error[ycxx]
  n += __builtin_ctzg(s); //! error
  n += __builtin_popcountg(p); //! error
  n += __builtin_ffsg(1u); //! error
  n += __builtin_clzg(f); //! error
  return n;
}

int fallbacks(unsigned x, Convertible s) {
  int n = 0;
  n += __builtin_ctzg(x, 1u); //! error
  n += __builtin_clzg(x, 1L); //! error
  n += __builtin_ctzg(x, 1LL << 40); //! error
  n += __builtin_clzg(x, 2.5); //! error
  n += __builtin_ctzg(x, s); //! error
  n += __builtin_clzg(x, &n); //! error
  return n;
}

int arity(unsigned x) {
  int n = 0;
  n += __builtin_ctzg(); //! error
  n += __builtin_clzg(x, 1, 2); //! error
  n += __builtin_popcountg(x, 1); //! error
  return n;
}
