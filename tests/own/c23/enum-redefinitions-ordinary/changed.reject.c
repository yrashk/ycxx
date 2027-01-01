// N3096 6.7.2.3p8. The name matches but its value changes.
enum Signal { Low = -1, High = 1 };
enum Signal { Low = -1, High = 2 };
//! error[gcc]@3:25
//! error[gcc]@3:25
//! error[clang]@3:6
//! error[ycxx]@3:6
