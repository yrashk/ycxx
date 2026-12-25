// N3220 6.5.3.3 and 6.5.17.2. Function decay preserves the incompatible signature.
#include "api.h"
int pair(int x, int y);
int bad(void) {
    return invoke(pair, 2); //! error:19
}
