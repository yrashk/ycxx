// N3096 6.5.2.2. Adjustment preserves the required callback argument.
int invoke(int cb(int)) { return cb(); }
//! error[ycxx]@2:37
//! error[gcc]@2:34
//! error[clang]@2:37
