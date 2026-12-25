enum { Negative = -3 };
struct Buffer { int slots[Negative]; };
//! error[gcc]@2:21
//! error[clang]@2:27
//! error[ycxx]@2:27
