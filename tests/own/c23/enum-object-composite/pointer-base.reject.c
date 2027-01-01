// N3096 6.7.2.2p20 and 6.2.7.
enum State : int;
extern enum State *slot;
extern unsigned int *slot;
//! error@4:22
