// N3220 6.5.3.2. A second pointer cannot supply the integer index.
#include "record.h"
int read_key(Entry *p) {
    int key = p[p].key;
    return p != 0 && key;
}
//! error[ycxx]@4:17
//! error[gcc]@4:16
//! error[clang]@4:16
