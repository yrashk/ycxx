// N3096 6.7.10. No positional destination follows the final member.
// FLAGS: -pedantic-errors
#include "api.h"
int bad(void) {
    return (struct Range){.limit = 5, 6}.limit; //! error:39
}
