// N3096 6.7.2.2p15, 6.5.1.1p2-4 and 6.7.11. No value of state is read.
enum Mode : int { Off, On };
extern enum Mode state;
static_assert(_Generic(state, int: 1));
static_assert(_Generic(state, enum Mode: 1, default: 0));
