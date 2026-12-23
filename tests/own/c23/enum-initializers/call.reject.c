// N3096 6.6p3,8. The initializer would evaluate a function call.
int available(void);
enum { Limit = (unsigned int)available() };
//! error[gcc]@3:8
//! error[clang]@3:30
//! error[ycxx]@3:30
