struct IncompleteInner {
  int leader;
  short cells[3][];
};
//! error[ycxx]@3:17
//! error[gcc]@3:9
//! error[clang]@3:14
