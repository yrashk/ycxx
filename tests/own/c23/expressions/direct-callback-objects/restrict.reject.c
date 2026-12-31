// N3096 6.7.3. A restricted pointer must point to an object type.
int (*restrict callback)(int);
//! error[ycxx]@2:7
//! error[gcc]@2:1
//! error[clang]@2:6
