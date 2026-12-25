// N3220 6.7.3.3p8. The two definitions list different enumerators.
enum Band : int { low = 1 };
enum Band : int { high = 2 };
//! error[ycxx]@3:6
//! error[gcc]@3:19
//! error[clang]@3:6
