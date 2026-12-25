// [expr.call]. The selected function pointer requires a second argument.
#include "meter.h"
int bad() {
    Meter m = {17, add, 10};
    return m.step(&m); //! error
}
