// [dcl.attr.indet]/1 requires automatic storage duration for block variables.
// XFAIL: clang Clang 23 ignores the unknown indeterminate attribute.
// XFAIL: ycxx accepts indeterminate on variables with static storage duration (#305).
#if defined(__GNUC__) && !defined(__clang__) && __has_cpp_attribute(indeterminate)
// GCC diagnoses this constraint with an attribute warning by default.
#pragma GCC diagnostic error "-Wattributes"
#endif

int global [[indeterminate]] = 2;  //! error
int read() {
  static int value [[indeterminate]] = 40;  //! error
  return value + global;
}
