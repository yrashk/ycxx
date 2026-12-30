// [expr.sub] and [expr.assign]. Array elements remain const.
#include "frame.h"
int bad() {
    Frame r = {};
    r.values[1] = 7; //! error
    return 0;
}
