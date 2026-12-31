// N3096 6.7.10. The row does not exist even though the field name is valid.
#include "api.h"
void bad(void) {
    static struct Span rows[2] = {
        [2].step = 3 //! error:10
    };
}
