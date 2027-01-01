// N3096 6.6 and 6.7.10. The static initializer must be constant.
// FLAGS: -pedantic-errors
int source = 7;
int *bad = &(static int){source};
//! error[ycxx]@4:26
//! error[gcc]@4:26
//! error[clang]@4:14
