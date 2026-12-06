// #2597: the checked integer builtins refuse a floating operand, a pointer to a const result and
// a result that is not a pointer.
bool f(double d, int i, const int* constant) {
  int r = 0;
  return __builtin_add_overflow(d, 1, &r) ||  //! error
         __builtin_sub_overflow(i, d, &r) ||  //! error
         __builtin_add_overflow(i, 1, constant) ||  //! error
         __builtin_mul_overflow(i, 1, r);  //! error
}
