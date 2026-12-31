// N3096 6.5.16.1 and 6.7.10p12. Initialization cannot discard pointee const.
#include "api.h"
const Sample *read_only(int);
void bad(int key) {
    Sample *p = read_only(key);
}
//! error[ycxx]@5:17
//! error[gcc]@5:17
//! error[clang]@5:13
