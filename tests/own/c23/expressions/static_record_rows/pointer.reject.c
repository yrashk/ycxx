// N3096 6.7.10 and 6.5.16.1. A nonzero integer cannot initialize a pointer.
#include "api.h"
void build(void) {
    static struct Row rows[2] = {
        {4, 7} //! error:13
    };
}
