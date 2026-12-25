enum { Empty = 0 };
struct Buffer { int slots[Empty]; };
//! error[gcc]@2:21
//! error[clang]@2:27
//! error[ycxx]@2:27
