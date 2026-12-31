// N3096 6.5.2.2. Subscripting does not remove the parameter list.
#include "api.h"
int bad(int i) {
    return table[i]();
}
//! error[ycxx]@4:21
//! error[gcc]@4:12
//! error[clang]@4:21
