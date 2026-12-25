// [expr.eq] and [conv.ptr]. The integer one cannot convert to a pointer.
typedef struct Pending Ticket;
int missing(Ticket *p) {
    return p == 1; //! error
}
