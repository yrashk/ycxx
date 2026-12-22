// N3220 6.2.3p1 and 6.7.7.4p14. The ordinary typedef and the tag denote different types.
typedef int *Ticket;
struct Ticket;
int check(struct Ticket *entry);
int check(Ticket entry); //! error:5
