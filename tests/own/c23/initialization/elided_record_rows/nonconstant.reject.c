// N3096 6.6 and 6.7.10. The positional clause starts a new static row.
#include "api.h"
void bad(int n) {
    static struct Span rows[] = {
        [0].step = 17, n //! error:24
    };
}
