// N3096 6.6p7-8. Casting an object read does not make it an integer constant expression.
typedef unsigned int Count;
int size = 4;
enum { Limit = (Count)size };
//! error[gcc]@4:8
//! error[clang]@4:23
//! error[ycxx]@4:23
