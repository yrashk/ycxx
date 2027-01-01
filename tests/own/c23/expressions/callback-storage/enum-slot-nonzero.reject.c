// N3096 6.3.2.3p3 and 6.5.16.1. A nonzero enumerator is not a null pointer constant.
// FLAGS: -pedantic-errors
typedef int (*Action)(int);
enum Value { Zero = 0, One = 1 };
Action slot = One;
//! error[ycxx]@5:15
//! error[gcc]@5:15
//! error[clang]@5:8
