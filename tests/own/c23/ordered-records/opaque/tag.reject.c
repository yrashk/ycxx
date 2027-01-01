// N3096 6.2.7 and 6.7. Same-scope declarations must agree on the pointed-to tag.
struct Ticket;
struct Pass;
int relay(struct Ticket *);
int relay(struct Pass *);
//! error@5:5
