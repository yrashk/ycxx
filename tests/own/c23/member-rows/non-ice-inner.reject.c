extern int run_bound;
struct NonIceInner {
  int cells[3][run_bound];
  int trailer;
};
//! error[ycxx]@3:16
//! error[gcc]@3:7
//! error[clang]@3:7
