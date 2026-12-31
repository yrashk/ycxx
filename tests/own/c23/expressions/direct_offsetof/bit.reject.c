// N3096 7.21. Compile-only builtin diagnostic for a non-addressable bit-field.
struct Packed { unsigned tag : 2; };
enum { Offset = __builtin_offsetof(struct Packed, tag) };
//! error[ycxx]@3:51
//! error[gcc]@3:43
//! error[clang]@3:51
