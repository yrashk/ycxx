// N3096 6.5.2.3. The literal has no such member.
#include "api.h"
int bad(int n)
{
    int value = {(struct Pair){n, 7}.missing};
    return value;
}
//! error[ycxx]@5:38
//! error[gcc]@5:37
//! error[clang]@5:38
