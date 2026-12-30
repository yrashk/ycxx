// [class.copy.assign]. The source has no conversion to the destination class.
#include "api.h"
struct Other { int before; int values[3]; int after; };
int bad() {
    Row dst = {};
    Other src = {};
    dst = src; //! error
    return 0;
}
