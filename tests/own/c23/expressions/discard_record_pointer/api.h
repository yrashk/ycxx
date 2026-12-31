struct Entry { int value; };
typedef struct Ticket Ticket;

void record(int);
void ignore(struct Entry *, Ticket *, const struct Entry *);
int shadow(const Ticket *, int);
