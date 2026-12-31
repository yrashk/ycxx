// N3096 6.8.6.4 and 6.5.16.1. A record value cannot supply a pointer result.
#include "api.h"
void *bad(int input) {
    Token token;
    token.value = input;
    return token;
}
//! error[ycxx]@6:12
//! error[gcc]@6:12
//! error[clang]@6:12
