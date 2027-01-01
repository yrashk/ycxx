// N3096 6.7.2.2p18, 6.7.10 and 6.9.2.
enum State : int { Idle, Active };
enum State read_state(void);
static enum State current = read_state();
//! error@4:29
