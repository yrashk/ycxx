// N3096 6.2.3 and 6.7.10. The field must belong to the selected element.
#include "api.h"
void bad(void) {
    struct Span rows[2] = {
        [1].stride = 7 //! error:13
    };
}
