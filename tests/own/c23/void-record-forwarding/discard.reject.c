// N3096 6.5.2.2p2 and 6.5.16.1p1. Forwarding cannot remove pointee const.
struct Ticket;
void edit(struct Ticket *);
void relay(const struct Ticket *ticket) {
    edit(ticket); //! error:10
}
