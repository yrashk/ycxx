// N3096 6.2.2 and 6.9.2. The first declaration gives the object external linkage.
// FLAGS: -pedantic-errors
extern struct Pair { int x; int y; } item;
static struct Pair item;
//! error@4:20
