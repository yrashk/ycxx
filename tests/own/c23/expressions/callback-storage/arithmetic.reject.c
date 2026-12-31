// N3096 6.5.6. A function pointer cannot supply the object pointer for addition.
// FLAGS: -pedantic-errors
typedef int (*Action)(int);
int adjust(int);
Action slot = adjust + 1;
//! error[ycxx]@5:15
//! error[gcc]@5:22
//! error[clang]@5:22
