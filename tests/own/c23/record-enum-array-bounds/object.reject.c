extern int quantity;
struct Buffer { int slots[quantity]; };
//! error[gcc]@2:21
//! error[clang]@2:21
//! error[ycxx]@2:27
