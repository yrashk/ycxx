// N3096 6.7.2.2p11 and 6.7.11. The predicate is false after signed subtraction.
enum { Step = 11U };
static_assert(Step - 12 >= 0, "step too small");
//! error[gcc]@3:1
//! error[clang]@3:15
//! error[ycxx]@3:15
