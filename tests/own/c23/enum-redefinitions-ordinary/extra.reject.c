// N3096 6.2.7 and 6.7.2.3p1. The second list adds High.
enum Signal { Low = -1 };
enum Signal { Low = -1, High = 1 };
//! error[gcc]@3:25
//! error[clang]@3:6
//! error[ycxx]@3:6
