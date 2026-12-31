// N3096 6.5.16.1 and 6.7.10. A pointer cannot initialize an unsigned short.
// FLAGS: -pedantic-errors
#include "api.h"
void bad(int *p) {
    struct Meter local = {.units = p}; //! error:36
}
