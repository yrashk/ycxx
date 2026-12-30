// N3096 6.3.2.1p1 and 6.5.16p2. A const array element prevents whole-object assignment.
#include "frame.h"
int bad(void) {
    struct Frame dst = {};
    struct Frame src = {7};
    dst = src; //! error:9
    return 0;
}
