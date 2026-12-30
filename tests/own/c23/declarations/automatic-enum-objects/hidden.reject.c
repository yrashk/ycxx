// N3096 6.2.1 and 6.7.10. The pointer parameter hides the enumerator.
#include "api.h"
int bad(int *Ready) {
    Status status = Ready;
    return 0;
}
//! error[ycxx]@4:21
//! error[gcc]@4:21
//! error[clang]@4:12
