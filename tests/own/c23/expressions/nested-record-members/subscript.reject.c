// N3096 6.7.10. A nested structure does not acquire an array level.
#include "api.h"
struct Box bad = {.p[0].a = 1};
//! error[ycxx]@3:21
//! error[gcc]@3:22
//! error[clang]@3:21
