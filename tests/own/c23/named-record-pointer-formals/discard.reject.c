// N3096 6.5.2.2p2 and 6.5.16.1p1. A forwarded pointer cannot lose pointee const.
typedef struct Pending Ticket;
int edit(struct Pending *);
int relay(const Ticket *slot) {
    return edit(slot); //! error:17
}
