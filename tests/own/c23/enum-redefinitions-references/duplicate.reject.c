// N3096 6.7 and 6.7.2.2. The second definition cannot declare C twice.
enum R { C = 7 };
enum R { C = C, C = 7 };
//! error[gcc]@3:17
//! error[gcc]@3:17
//! error[clang]@3:6
//! error[ycxx]@3:17
