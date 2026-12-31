// N3096 6.7.10. The designator must name a direct member.
#include "api.h"
int bad(void) {
    return (struct Range){.missing = 9}.low; //! error:28
}
