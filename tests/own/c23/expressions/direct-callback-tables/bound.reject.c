// N3096 6.7.6.2. A constant array bound must be positive.
// FLAGS: -pedantic-errors
int (*table[0])(int);
//! error[ycxx]@3:13
//! error[gcc]@3:7
//! error[clang]@3:13
