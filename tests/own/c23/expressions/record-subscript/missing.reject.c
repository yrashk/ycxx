// N3220 6.5.3.4. The selected record has no such member.
#include "record.h"
int read_key(const Entry *p) {
    int key = p[1].gone;
    return key;
}
//! error[ycxx]@4:20
//! error[gcc]@4:19
//! error[clang]@4:20
