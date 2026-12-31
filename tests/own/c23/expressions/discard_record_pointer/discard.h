#include "api.h"

void ignore(struct Entry *entry, Ticket *ticket, const struct Entry *view) {
    (void)entry;
    (void)ticket;
    (void)view;
    record(17);
}

int shadow(const Ticket *ticket, int result) {
    (void)ticket;
    {
        int ticket = 23;
        (void)ticket;
        record(ticket);
    }
    (void)ticket;
    return result;
}
