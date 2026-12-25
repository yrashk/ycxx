// N3220 6.7.7.2p1-2 and 6.7.7.4p14. Both qualifiers apply to the pointed-to type.
typedef struct Register { int bits; } Port;
typedef const volatile struct Register *View;
View inspect(void);
const Port volatile *inspect(void);
volatile const struct Register *inspect(void);
