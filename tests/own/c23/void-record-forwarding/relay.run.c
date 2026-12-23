// N3096 6.3.2.1p2, 6.5.2.2, 6.8.6.4 and 6.9.1.
// PEER: observer.c
// EXIT: 0

struct Ticket;
struct Node { int value; };

void observe_ticket(const struct Ticket *);
void observe_pair(const struct Node *, struct Node *);

void relay_ticket(const struct Ticket *const ticket) {
    observe_ticket(ticket);
    return;
}

void reverse_pair(struct Node *first, struct Node *second) {
    observe_pair(second, first);
}
