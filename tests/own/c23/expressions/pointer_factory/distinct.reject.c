// N3096 6.2.7, 6.5.16.1 and 6.7.10p12. Equal layouts do not make the results compatible.
#include "api.h"
struct Copy { int serial; int value; };
struct Copy *duplicate(int);
void bad(int key) {
    Sample *p = duplicate(key);
}
//! error[ycxx]@6:17
//! error[gcc]@6:17
//! error[clang]@6:13
