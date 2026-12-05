// The <math.h> comparison macros need a floating operand, as in GCC and Clang (#1625).
int compare(int x, long y) {
  return __builtin_isgreater(x, y); //! error
}
