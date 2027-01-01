// N3096 6.7.2.3. The visible tag denotes a structure.
// FLAGS: -pedantic-errors
struct Mode { int value; };
int state(enum Mode);
//! error[gcc]@4:16
//! error[gcc]@4:16
//! error[clang]@4:11
//! error[ycxx]@4:16
