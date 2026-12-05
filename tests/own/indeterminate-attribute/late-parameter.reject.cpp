// [dcl.attr.indet]/2 requires the attribute on the first declaration.
// XFAIL: clang Clang 23 ignores the unknown indeterminate attribute.
// XFAIL: ycxx does not check the first declaration for indeterminate (#305).
int read(int value);
int read(int value [[indeterminate]]) { return value; }  //! error
