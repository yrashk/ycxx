// [conv.qual] and [expr.call]. Passing the pointer would discard pointee const.
typedef struct Pending Ticket;
int edit(struct Pending *);
int relay(const Ticket *slot) {
    return edit(slot); //! error
}
