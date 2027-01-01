// N3096 6.5.2.5 and 6.7.1. A storage class cannot be repeated.
// FLAGS: -pedantic-errors
int *bad = &(static static int){5};
//! error[ycxx]@3:21
//! error[gcc]@3:1
//! error[clang]@3:14
