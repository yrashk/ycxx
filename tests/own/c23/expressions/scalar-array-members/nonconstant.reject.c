// N3096 6.6 and 6.7.10. A file-scope initializer cannot read an ordinary variable.
#include "api.h"
extern int count;
struct Packet bad = {.buf = {count}};
//! error@4:30
