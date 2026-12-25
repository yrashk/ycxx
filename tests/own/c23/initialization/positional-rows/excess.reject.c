// N3220 6.7.11. An empty first row occupies the only element.
// FLAGS: -pedantic-errors
#include "row.h"
int bad(void) {
    struct Row rows[1] = {{}, {1, 2}}; //! error:31
    return 0;
}
