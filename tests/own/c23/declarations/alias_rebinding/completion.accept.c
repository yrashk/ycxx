// N3096 6.2.3 and 6.7.2.3. Only the tag selected by the alias chain completes it.
struct Ticket;
typedef struct Stub Ticket;
typedef Ticket Receipt;
typedef Receipt Proof;
struct Ticket { char mark; };
struct Stub { int serial; int check; };
typedef struct Stub Proof;
struct Ledger { Proof last; };
static_assert(sizeof(Proof) == sizeof(struct Stub));
static_assert(sizeof(struct Ledger) > sizeof(struct Ticket));
