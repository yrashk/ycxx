// N3096 6.2.1 and 6.5.3.2. A tag alone does not declare an object with that name.
struct Ticket { int code; };
int inspect(struct Ticket *);
int check(void) {
    return inspect(&Ticket); //! error
}
