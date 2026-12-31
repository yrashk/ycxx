// N3096 6.2.3 and 6.7.10. Only the enclosing type has a suffix member.
#include "api.h"
void bad(void) {
    struct Packet packet = {
        .part.suffix = 13 //! error:15
    };
}
