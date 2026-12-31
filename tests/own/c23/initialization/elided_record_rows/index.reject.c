// N3096 6.6 and 6.7.10. A field suffix still requires a constant array designator.
#include "api.h"
void bad(int n) {
    struct Span rows[3] = {
        [n].low = 5 //! error:10
    };
}
