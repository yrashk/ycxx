// N3096 6.2.1p7. The skipped operand must still name a visible enumerator.
enum { Ready = 1 };
static_assert(Ready || Later);
enum { Later = 1 };
//! error[gcc]@3:24
//! error[gcc]@3:15
//! error[clang]@3:24
//! error[ycxx]@3:24
