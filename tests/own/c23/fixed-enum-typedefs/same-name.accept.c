// N3096 6.2.3 and 6.7.8. The typedef and the tag can use the same spelling.
typedef enum Signal : short { Off = 0, On } Signal;
typedef enum Signal Signal;
static_assert(sizeof(Signal) == sizeof(short));
static_assert(sizeof(enum Signal) == sizeof(Signal));
static_assert(On == 1);
