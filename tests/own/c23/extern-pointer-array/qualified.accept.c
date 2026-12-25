// N3096 6.2.7 and 6.7.6.1. Qualifier order does not change either type.
typedef unsigned short Code;
extern const volatile Code *volatile const ports[2 + 1];
extern volatile const unsigned short *const volatile ports[3];
extern volatile int *readings[2];
extern int volatile *readings[2u];
extern int *volatile slots[4];
extern signed int *volatile slots[0x4];
