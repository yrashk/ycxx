// N3096 6.7.2.3. The first pointer declaration introduced a structure tag.
// FLAGS: -pedantic-errors
extern struct End *slot;
union End { int code; };
//! error[gcc]@4:7
//! error[clang]@4:1
//! error[ycxx]@4:7
