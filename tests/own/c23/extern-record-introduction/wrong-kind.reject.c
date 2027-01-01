// N3096 6.7.2.3 and 6.9.2. The object declaration already introduced a structure tag.
// FLAGS: -pedantic-errors
extern struct Pair item;
union Pair { int x; int y; };
//! error[gcc]@4:7
//! error[clang]@4:1
//! error[ycxx]@4:7
