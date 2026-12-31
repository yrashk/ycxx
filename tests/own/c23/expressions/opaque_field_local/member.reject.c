// N3096 6.5.2.3p2. The cast operand must name a member of Session.
#include "api.h"
int bad(struct Session *session) {
    State *state;
    state = (State *)session->missing;
    return 0;
}
//! error[ycxx]@5:31
//! error[gcc]@5:29
//! error[clang]@5:31
