// [conv.ptr]. A zero-valued enumerator is not an integer literal.
#include "api.h"
void *bad() {
    return Empty; //! error
}
