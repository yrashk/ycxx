// N3096 6.2.1 and 6.5.16.2p1. The pointer parameter hides the integer step.
#include "api.h"
void bad(int *Step) {
    for (int i = 0; i < 5; i += Step) //! error:30
        record(i);
}
