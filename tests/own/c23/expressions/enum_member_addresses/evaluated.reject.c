// N3220 6.6 and 6.7.12. A member address is not an integer constant expression.
enum Mode { first, last };
struct Entry { enum Mode mode; };
static_assert(&((struct Entry *)0)->mode);
//! error[gcc]@4:15
//! error[clang]@4:15
//! error[ycxx]@4:18
