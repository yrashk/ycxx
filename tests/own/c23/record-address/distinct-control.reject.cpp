// [expr.call] and [conv.ptr]. These two class pointer types are unrelated.
struct Ticket { int code; };
struct Stub { int code; };
int pair(struct Ticket *, const struct Ticket *);
int check(void) {
    struct Ticket first;
    struct Stub second;
    return pair(&first, &second); //! error
}
