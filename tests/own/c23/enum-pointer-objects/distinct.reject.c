// N3096 6.7.2.2p16 and 6.5.3.2.
enum A : int { First };
enum B : int { Second };
enum A item, *p;
enum B other;
void bad(void) { p = &other; }
//! error[gcc]@6:20
//! error[clang]@6:20
//! error[ycxx]@6:22
