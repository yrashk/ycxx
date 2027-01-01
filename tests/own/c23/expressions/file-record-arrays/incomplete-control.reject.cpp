// [dcl.array] and [basic.types.general]. The element type must be complete at the definition.
struct P;
struct P rows[2] = {};
//! error[gcc]@3:10
//! error[gcc]@3:10
//! error[clang]@3:10
//! error[ycxx]@3:20
