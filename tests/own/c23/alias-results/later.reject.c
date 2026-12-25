// N3096 6.2.1p7 and 6.2.3p1. Only the tag is visible at the prototype.
struct State;
State *create(void); //! error:1
typedef struct State State;
