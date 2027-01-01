// N3096 6.2.7 and 6.7.2.3. Named member w has a distinct tagless type.
// FLAGS: -fcompat=clang -pedantic-errors
// XFAIL: gcc #5009 GCC rejects the distinct member types.
struct S { union { struct { int x; } w; }; };
struct S { union { struct { int x; } w; }; };
