// N3096 6.2.7. A changed leaf breaks the match.
struct S { union { struct { int x; }; }; };
struct S { union { struct { long x; }; }; };
//! error[gcc]@3:27
//! error[clang]@3:20
//! error[ycxx]@3:8
