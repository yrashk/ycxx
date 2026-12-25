// N3096 6.5.2.3. Arrow selection requires a member of the pointed-to type.
#include "entry.h"
int compare(const struct Entry *p) {
    return p->other < 0;
}
//! error[ycxx]@4:15
//! error[gcc]@4:13
//! error[clang]@4:15
