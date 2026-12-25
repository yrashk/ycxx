// N3220 6.2.7, 6.5.17.2 and 6.7.11. A nested declaration keeps its own pointee type.
#include "node.h"
struct Other;
int check(struct Other *start) {
    {
        Node *p = start;
        return p == 0;
    }
}
//! error[ycxx]@6:19
//! error[gcc]@6:19
//! error[clang]@6:15
