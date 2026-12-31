// N3096 6.5.2.3p1. The locally declared record has no stamp member.
#include "api.h"
unsigned int bad(int input) {
    Token token;
    token.stamp = input;
    return 0;
}
//! error[ycxx]@5:11
//! error[gcc]@5:10
//! error[clang]@5:11
