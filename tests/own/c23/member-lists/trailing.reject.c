// N3096 6.7.2.1p1. A comma requires a following member declarator.
struct R { int a,; };
//! error[ycxx]@2:18
//! error[gcc]@2:18
//! error[gcc]@2:20
//! error[clang]@2:18
