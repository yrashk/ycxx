// N3220 6.2.1 and 6.5.2. The loop body ends before the controlling expression.
#include "range.h"
void bad(int *out) {
    do {
        int stop = 1;
        *out = stop;
    } while (stop); //! error:14
}
