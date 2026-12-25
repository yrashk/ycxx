// N3220 6.7.3.4p1. A union definition cannot complete a structure tag.
struct State;
typedef union State { int value; } State; //! error
