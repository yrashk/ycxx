struct ZeroInner {
  int cells[3][0];
  int trailer;
};
//! error[ycxx]@2:16
//! error[gcc]@2:7
//! error[clang]@2:16
