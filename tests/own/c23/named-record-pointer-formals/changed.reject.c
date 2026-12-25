// N3096 6.7p4 and 6.7.6.3p14. The definition changes the declared pointee qualification.
typedef struct Pending Ticket;
int observe(const struct Pending *);
int observe(Ticket *slot) { return 0; } //! error:5
