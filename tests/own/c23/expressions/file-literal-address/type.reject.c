// N3096 6.5.16.1 and 6.7.10. int and long are incompatible pointed-to types.
// FLAGS: -pedantic-errors
long *bad = &(int){11};
//! error[ycxx]@3:13
//! error[gcc]@3:13
//! error[clang]@3:7
