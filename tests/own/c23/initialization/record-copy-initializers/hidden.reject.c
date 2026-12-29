// N3220 6.2.1 and 6.5.3.2. The local declaration already hides the pointer.
#include "row.h"
int invalid(const struct Row *p) {
    {
        struct Row p = p[0];
        return p.key;
    }
}
//! error[ycxx]@5:24
//! error[gcc]@5:25
//! error[clang]@5:25
