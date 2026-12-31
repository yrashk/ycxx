// N3096 6.5.16.1. The cast result points to a const object.
#include "api.h"
int bad(struct Session *session) {
    State *state;
    state = (const State *)session->payload;
    return 0;
}
//! error[ycxx]@5:14
//! error[gcc]@5:11
//! error[clang]@5:11
