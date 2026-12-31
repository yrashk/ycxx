struct Block { int prefix; int words[5]; int guard; };

unsigned long measure(struct Block *);
unsigned long grouped(const struct Block *);
unsigned long observe(const struct Block *, unsigned long);
