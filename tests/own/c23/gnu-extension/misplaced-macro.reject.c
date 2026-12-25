#define DECL_PREFIX __extension__
int DECL_PREFIX misplaced;
//! error[ycxx]@2:5
//! error[gcc]@1:21
//! error[clang]@2:5
