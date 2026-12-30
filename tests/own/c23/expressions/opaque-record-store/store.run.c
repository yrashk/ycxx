// N3096 and N3220 6.3.2.3p7.
// PEER: observer.cpp
// EXIT: 0

#include "store.h"

int publish_callback(struct Holder *holder, int code)
{
    struct Record *selected;
    selected = (struct Record *)holder->acquire(code);
    holder->state = (struct Opaque *)selected;
    return 31;
}

int publish_guarded(struct Holder *holder, int code)
{
    struct Record *selected;
    selected = (struct Record *)acquire_direct(code);
    if (code != -1) {
        holder->state = (OpaqueAlias *)selected;
    }
    return 43;
}
