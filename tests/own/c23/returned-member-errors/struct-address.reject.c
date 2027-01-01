// N3096 6.5.2.3p7, 6.5.3.2 and 6.5.16.
struct Value { int x; int y; };
struct Value f(void);
int *bad(void) { return &f().x; }
//! error[ycxx]@4:26
//! error[clang]@4:25
//! error[gcc]@4:25
