// N3096 6.3.2.3p7, 6.5.2.3, 6.5.4 and 6.5.16.1.
// PEER: observer.cpp
// EXIT: 0
#include "api.h"

int recover(struct Session *session) {
    State *state;
    state = (State *)session->payload;
    return inspect(state);
}

int read_count(const struct Session *session) {
    const State *state;
    state = (const State *)session->payload;
    return state->count;
}
