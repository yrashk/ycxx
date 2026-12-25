// N3096 6.2.1p7 and 6.2.3p1. A visible tag does not supply a later typedef name.
struct State;
int reset(State *state); //! error:11
typedef struct State State;
