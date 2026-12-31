// N3096 6.2.7 and 6.5.16.1. A cast to a different tag cannot supply State *.
#include "api.h"
struct Other { int guard; int count; };
int bad(struct Session *session) {
    State *state;
    state = (struct Other *)session->payload;
    return 0;
}
//! error[ycxx]@6:14
//! error[gcc]@6:11
//! error[clang]@6:11
