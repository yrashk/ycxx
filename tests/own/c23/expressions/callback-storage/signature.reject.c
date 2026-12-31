// N3096 6.7.10 and 6.5.16.1. A binary function cannot initialize a unary slot.
// FLAGS: -pedantic-errors
typedef int (*Action)(int);
int combine(int, int);
Action slot = combine;
//! error[ycxx]@5:15
//! error[gcc]@5:15
//! error[clang]@5:8
