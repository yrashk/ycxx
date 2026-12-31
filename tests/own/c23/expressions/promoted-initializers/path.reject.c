// N3096 6.7.10. The promoted integer is not a structure.
#include "records.h"
int bad(void)
{
    struct Point point = {.x.y = 97};
    return 0;
}
//! error[ycxx]@5:30
//! error[gcc]@5:27
//! error[clang]@5:29
