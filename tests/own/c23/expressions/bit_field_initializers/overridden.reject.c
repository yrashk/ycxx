// N3096 6.5.16.1 and 6.7.10. Overriding the pointer does not cure its type error.
// FLAGS: -pedantic-errors
#include "api.h"
void bad(int *p) {
    struct Reading r = {.delta = p, .delta = 3}; //! error:34
}
