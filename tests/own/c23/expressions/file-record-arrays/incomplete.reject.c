// N3096 6.7.6.2. A fixed bound cannot supply the missing element type definition.
struct P;
struct P rows[2] = {};
//! error[gcc]@3:10
//! error[clang]@3:14
//! error[ycxx]@3:14
