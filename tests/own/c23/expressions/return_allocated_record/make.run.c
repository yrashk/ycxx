// N3096 6.3.2.3, 6.5.2.2, 6.5.3.4, 6.5.4 and 6.8.6.4.
// PEER: observer.cpp
// EXIT: 0
#include "api.h"

Entry *make_entry(void) {
    return (Entry *)allocate(sizeof(Entry));
}

const struct Entry *make_view(void) {
    return (const struct Entry *)allocate(sizeof(struct Entry));
}

struct Ticket *make_ticket(unsigned long bytes) {
    return (struct Ticket *)allocate(bytes);
}
