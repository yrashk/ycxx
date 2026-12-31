// [conv.qual] and [expr.call]. Forwarding must preserve const.
extern "C" {
#include "api.h"
}
int bad(Change change, const int *value) {
    return change(value); //! error:19
}
