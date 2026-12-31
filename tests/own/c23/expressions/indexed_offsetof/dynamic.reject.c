// N3096 6.6, 6.7.2.2 and 7.21. An enumerator requires a constant expression.
// FLAGS: -pedantic-errors
#include "shelf.h"
extern int position;
enum { Bad = __builtin_offsetof(Rack, labels[position]) };
//! error[ycxx]@5:46
//! error[gcc]@5:8
//! error[clang]@5:46
