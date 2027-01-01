// N3096 6.2.7 and 6.7.2.3. Named member w has a distinct tagless type.
// FLAGS: -fcompat=spec -pedantic-errors
// XFAIL: clang #5009 Clang accepts matching named tagless members.
struct S { union { struct { int x; } w; }; };
struct S { union { struct { int x; } w; }; };
//! error[gcc]@5:27
//! error[ycxx]@5:8
//! error[clang]@5:8
