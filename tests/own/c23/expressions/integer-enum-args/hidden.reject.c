// N3096 6.2.1 and 6.5.5p2. The pointer parameter hides the enumerator.
#include "api.h"
void bad(int *Width) {
    reserve_bytes(sizeof(int) * Width);
}
//! error[ycxx]@4:33
//! error[gcc]@4:31
//! error[clang]@4:31
