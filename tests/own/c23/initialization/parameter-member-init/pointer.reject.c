// N3096 6.5.16.1 and 6.7.10. A pointer parameter cannot initialize the suffix.
#include "api.h"
int bad(int x, int *y) {
    struct Frozen r = {x, {}, y}; //! error:31
    return 0;
}
