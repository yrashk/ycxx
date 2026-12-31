// N3220 6.2.7 and 6.7.3.4. Equal layouts do not give different tags the same type.
// XFAIL: clang #4405 Clang accepts the two nested tags and keeps the first definition.
struct Start { int sample; };
struct End { int sample; };
struct Batch { struct Start data; };
struct Batch { struct End data; };
//! error[ycxx]@6:8
//! error[gcc]@6:23
//! error[clang]@6:8
