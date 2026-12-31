// N3096 6.5.2.5. The definition below cannot complete the literal in time.
struct Later;
struct Later *bad = &(struct Later){};
struct Later { int x; };
//! error[ycxx]@3:30
//! error[gcc]@3:36
//! error[clang]@3:22
