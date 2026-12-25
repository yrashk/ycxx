// N3096 6.7.6.2. The bound constraint applies even in a prototype.
int inspect(int values[const 0]);
//! error[gcc]@2:17
//! error[clang]@2:30
//! error[ycxx]@2:30
