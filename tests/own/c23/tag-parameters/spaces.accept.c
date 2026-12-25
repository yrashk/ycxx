// N3220 6.2.1p4 and 6.2.3p1. An ordinary name cannot hide the tag.
typedef int Ticket;
struct Ticket;
int check(struct Ticket *entry);
int check(struct Ticket *);
