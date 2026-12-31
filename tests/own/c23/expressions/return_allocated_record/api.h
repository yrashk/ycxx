struct Entry { int key; unsigned long count; };
typedef struct Entry Entry;
struct Ticket;

void *allocate(unsigned long bytes);
Entry *make_entry(void);
const struct Entry *make_view(void);
struct Ticket *make_ticket(unsigned long bytes);
