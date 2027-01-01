// N3096 6.7.2.3p1. The visible tag denotes a structure.
// FLAGS: -pedantic-errors
struct State { int code; };
typedef enum State Saved;
//! error[gcc]@4:14
//! error[gcc]@4:14
//! error[clang]@4:9
//! error[ycxx]@4:14
