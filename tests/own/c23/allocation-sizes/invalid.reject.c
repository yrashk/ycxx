// N3096 6.7.2. The unsigned specifier cannot qualify double.
unsigned long bad(void) { return sizeof(unsigned double); }
//! error[gcc]@2:50
//! error[clang]@2:41
//! error[ycxx]@2:50
