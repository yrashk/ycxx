// N3096 6.3.2.3 and 6.5.16.1. A function pointer is not an object pointer.
// FLAGS: -pedantic-errors
#include "api.h"
typedef int (*Callback)(int);
void bad(Callback item) {
    release(item); //! error:13
}
