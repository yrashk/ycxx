// N3096 6.6 and 6.7.10. A designated field also requires a constant at static duration.
#include "api.h"
void bad(int value) {
    static struct Row rows[2] = {
        {1, 2, 3},
        {.step = value} //! error:18
    };
}
