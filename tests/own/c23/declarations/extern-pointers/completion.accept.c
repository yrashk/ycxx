// N3096 6.2.7 and 6.7.2.3. Completing the tag preserves the earlier pointer's identity.
struct Ticket;
extern const struct Ticket *active;
typedef struct Ticket Pass;
struct Ticket { int value; };
extern const Pass *active;
extern Pass *standby;
extern struct Ticket *standby;
