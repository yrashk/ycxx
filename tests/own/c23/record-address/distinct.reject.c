// N3096 6.2.7 and 6.5.16.1. Equal size does not establish compatible pointer types.
struct Ticket { int code; };
struct Stub { int code; };
int pair(struct Ticket *, const struct Ticket *);
int check(void) {
    struct Ticket first;
    struct Stub second;
    return pair(&first, &second); //! error:25
}
