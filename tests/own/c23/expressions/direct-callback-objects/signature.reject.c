// N3096 6.7.10 and 6.5.16.1. Each declarator has its own function type.
// FLAGS: -pedantic-errors
int unary(int);
int (*ok)(int) = unary, (*bad)(int, int) = unary;
//! error[ycxx]@4:44
//! error[gcc]@4:44
//! error[clang]@4:27
