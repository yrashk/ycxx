typedef struct Ticket { int id; int cost; } Ticket;
typedef Ticket Pass;
typedef struct { int mark; } Badge;

struct Ticket *choose(unsigned int, const Ticket *, Pass *);
int check(const Pass *, const Ticket *, Ticket *);
int dispatch(int);
Badge *reserve(unsigned int, Badge *, Badge *);
int verify(Badge *, Badge *, Badge *);
int issue(int);
