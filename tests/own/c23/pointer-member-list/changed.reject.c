// N3220 6.2.7p1 and 6.7.7.2p2. The second declaration drops volatile from last.
#include "window.h"
struct Window {
    unsigned char tag;
    const Octet *const first, *last;
    unsigned char end;
};
//! error[gcc]@7:1
//! error[clang]@3:8
//! error[ycxx]@3:8
