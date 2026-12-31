// [dcl.init.list]. The nonconstant int requires a narrowing conversion.
// FLAGS: -pedantic-errors
#include "api.h"
void prepare(int n) {
    Meter local = {n}; //! error:20
}
