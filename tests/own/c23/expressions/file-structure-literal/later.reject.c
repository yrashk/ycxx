// N3096 6.2.1 and 6.7.8. A later typedef cannot name the literal's type here.
// FLAGS: -pedantic-errors
struct Cell { int value; };
struct Cell *bad = &(Alias){13};
typedef struct Cell Alias;
//! error@4:22
//! error[gcc]@4:28
//! error[gcc]@4:32
