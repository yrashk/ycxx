// [expr.call]. The returned operation requires one argument.
extern "C" {
#include "api.h"
}
int bad() {
    return pick()(); //! error
}
