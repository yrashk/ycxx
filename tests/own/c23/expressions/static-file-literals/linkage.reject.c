// N3096 6.5.2.5. The unnamed object cannot have an extern specifier.
// FLAGS: -pedantic-errors
int *bad = &(static extern int){5};
//! error[ycxx]@3:21
//! error[gcc]@3:21
//! error[gcc]@3:32
//! error[gcc]@3:35
//! error[clang]@3:14
