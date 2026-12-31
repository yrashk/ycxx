// N3096 6.2.1 and 6.5.2.5. The parameter hides the typedef in the ordinary name space.
#include "api.h"
int bad(int Sample) {
    return (Sample){1, 2}.value;
}
//! error[ycxx]@4:13
//! error[gcc]@4:20
//! error[clang]@4:20
