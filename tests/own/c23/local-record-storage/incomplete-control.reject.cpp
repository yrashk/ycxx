// [basic.types] and [class.name]. The class is incomplete at the object definition.
struct Ticket;
int reserve(void) {
    struct Ticket slot; //! error
    return 0;
}
struct Ticket { int value; };
