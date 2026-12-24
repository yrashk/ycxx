// N3096 6.2.2 and 6.9.2. A later declaration leaves the initialized definition intact.
struct Meter { unsigned long count; };
struct Meter total = {0x100000003UL};
extern struct Meter total;
