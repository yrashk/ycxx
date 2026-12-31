// N3096 6.5.2.2p2 and 6.5.15. The unselected call still needs its argument.
#include "api.h"
int bad(Transform cb) {
    return 0 ? cb() : 43;
}
//! error[ycxx]@4:19
//! error[gcc]@4:16
//! error[clang]@4:19
