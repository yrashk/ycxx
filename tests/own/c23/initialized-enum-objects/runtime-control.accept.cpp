// [dcl.enum] and [basic.start.dynamic]. C++ permits dynamic initialization.
enum State : int { Idle, Active };
enum State read_state(void);
static enum State current = read_state();
