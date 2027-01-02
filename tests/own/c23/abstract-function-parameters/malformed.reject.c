// N3096 6.7.6.3. A comma requires another parameter or an ellipsis.
int apply(int (int,), int);
//! error[ycxx]@2:20
//! error[gcc]@2:20
//! error[gcc]@2:23
//! error[clang]@2:20
