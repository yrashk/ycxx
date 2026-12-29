// N3096 6.7.10. The empty first row occupies the sole element.
// FLAGS: -pedantic-errors
#include "api.h"
int bad(void) {
    Bin rows[1] = {{}, {5, 7}}; //! error:24
    return 0;
}
