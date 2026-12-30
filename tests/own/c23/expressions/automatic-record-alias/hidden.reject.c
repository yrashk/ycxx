// N3096 6.2.1 and 6.7.8p3. The ordinary parameter hides the typedef name.
#include "api.h"
int bad(int Reading) {
    Reading current;
    return 0;
}
//! error[ycxx]@4:13
//! error[gcc]@4:12
//! error[clang]@4:12
