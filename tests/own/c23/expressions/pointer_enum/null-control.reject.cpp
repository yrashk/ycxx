// [conv.ptr]. A zero-valued enumerator is not an integer literal.
#include "api.h"
void bad() {
    unsigned char *selected = Absent; //! error
}
