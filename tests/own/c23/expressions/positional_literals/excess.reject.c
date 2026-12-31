// N3096 6.7.10. A fourth clause has no corresponding member.
// FLAGS: -pedantic-errors
#include "api.h"
int bad(void) {
    return (struct Point){1, 2, 3, 4}.x; //! error:36
}
