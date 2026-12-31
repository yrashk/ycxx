// N3096 6.7.2.1p1. The comma after a bit-field requires another declarator.
struct R { int a : 4,; };
//! error[ycxx]@2:22
//! error[gcc]@2:22
//! error[gcc]@2:24
//! error[clang]@2:22
