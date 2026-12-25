// N3096 6.7 and 6.7.2.3. The later definition cannot complete an earlier automatic object.
struct Ticket;
int reserve(void) {
    struct Ticket slot; //! error:19
    return 0;
}
struct Ticket { int value; };
