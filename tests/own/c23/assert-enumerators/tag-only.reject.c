// N3096 6.2.3p1 and 6.5.1p2. A tag alone cannot supply the missing ordinary name.
struct Limit;
enum { Width = 11 };
static_assert(Width == Limit);
//! error[gcc]@4:24
//! error[gcc]@4:15
//! error[clang]@4:24
//! error[ycxx]@4:24
