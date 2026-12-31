// [expr.static.cast], [expr.sizeof], [expr.call] and [stmt.return].
// PEER: observer.cpp
// EXIT: 0
extern "C" {
#include "api.h"

Entry *make_entry(void) {
    return static_cast<Entry *>(allocate(sizeof(Entry)));
}

const struct Entry *make_view(void) {
    return static_cast<const struct Entry *>(allocate(sizeof(struct Entry)));
}

struct Ticket *make_ticket(unsigned long bytes) {
    return static_cast<struct Ticket *>(allocate(bytes));
}
}
