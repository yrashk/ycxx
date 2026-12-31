// N3096 6.7.2.1 and 7.21. An incomplete type has no member layout.
struct Pending;
enum { Offset = __builtin_offsetof(struct Pending, code) };
//! error[ycxx]@3:43
//! error[gcc]@3:17
//! error[clang]@3:17
