// N3096 6.5.2.3. A complete referent still needs the selected member.
#include "api.h"
int bad(void)
{
    return external->missing;
}
//! error[ycxx]@5:22
//! error[gcc]@5:20
//! error[clang]@5:22
