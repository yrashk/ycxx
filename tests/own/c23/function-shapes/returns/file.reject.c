// N3096 6.6 and 6.7.10. A call is not a static initializer.
typedef int (*Poll)(void);
Poll choose(int);
static Poll p = choose(1);
//! error@4:17
