// [dcl.attr.indet]/1 forbids the argument clause, even when it is empty.
// XFAIL: clang Clang 23 ignores the unknown indeterminate attribute.
// XFAIL: ycxx accepts an argument clause for indeterminate (#305).
int read() {
  int value [[indeterminate()]] = 42;  //! error
  return value;
}
