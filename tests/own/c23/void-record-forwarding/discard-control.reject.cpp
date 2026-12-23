// [conv.qual] and [expr.call]. The pointer conversion loses const.
struct Ticket;
void edit(struct Ticket *);
void relay(const struct Ticket *ticket) {
    edit(ticket); //! error
}
