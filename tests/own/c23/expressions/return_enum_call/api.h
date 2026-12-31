typedef enum { Blocked = -23, Delivered = 37 } Receipt;
typedef Receipt Result;
typedef enum { Queue = 3, Flush = 11 } Action;

struct Sender { int serial; int count; };

Receipt submit(struct Sender *, const void *, unsigned long *, void *, unsigned long *, Action);
Result relay(struct Sender *, const void *, unsigned long, Action);
