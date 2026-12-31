// [expr.reinterpret.cast], [expr.ass] and [expr.ref].
// PEER: observer.cpp
// EXIT: 0
extern "C" {
#include "api.h"

int recover(Session *session) {
    State *state;
    state = reinterpret_cast<State *>(session->payload);
    return inspect(state);
}

int read_count(const Session *session) {
    const State *state;
    state = reinterpret_cast<const State *>(session->payload);
    return state->count;
}
}
