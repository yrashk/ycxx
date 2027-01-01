// N3096 6.7.6.1 and 6.9.2. The later pointer type conflicts with the definition.
// FLAGS: -pedantic-errors
struct Pair { int x; int y; } *item;
extern int *item;
//! error@4:13
