// N3096 6.7.2.3. The visible tag denotes a structure.
struct Entry { int value; };
union Entry bad = {};
//! error[ycxx]@3:7
//! error[gcc]@3:7
//! error[gcc]@3:13
//! error[clang]@3:1
