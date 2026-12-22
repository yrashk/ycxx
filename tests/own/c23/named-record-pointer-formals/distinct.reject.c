// N3096 6.2.7 and 6.5.2.2p2. The alias and the raw tag denote distinct pointee types.
typedef struct Sender Ticket;
struct Receiver;
int receive(struct Receiver *);
int relay(Ticket *slot) {
    return receive(slot); //! error:20
}
