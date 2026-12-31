// N3096 7.21. Compile-only builtin diagnostic for the final bit-field.
struct Flags { unsigned mode : 3; };
struct Box { int id; struct Flags flags; };
enum { Bad = __builtin_offsetof(struct Box, flags.mode) };
//! error[ycxx]@4:51
//! error[gcc]@4:40
//! error[clang]@4:51
