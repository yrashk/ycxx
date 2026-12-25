// N3096 6.2.1p7 and 6.2.3p1. The first parameter hides the typedef in the definition.
typedef struct Pending Ticket;
int relay(int Ticket, Ticket *slot) { return 0; } //! error:23
