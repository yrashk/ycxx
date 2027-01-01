// [expr.call]. The linked function pointer requires one argument.
#include "api.h"
int bad() {
    return active(); //! error
}
