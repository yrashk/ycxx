// N3096 6.2.1 and 6.7p3. Both declarations introduce an object in the same block.
#include "api.h"
void bad(void) {
    struct Reading current;
    Sample current; //! error:12
}
