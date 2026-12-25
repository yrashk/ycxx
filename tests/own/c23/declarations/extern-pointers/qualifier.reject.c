// N3096 6.7p4 and 6.7.6.1. The second declaration drops pointee const.
typedef struct Ticket Pass;
extern const Pass *active;
extern struct Ticket *active; //! error:23
