// [basic.link] and [basic.start.static]. The first declaration gives the object external linkage.
// FLAGS: -pedantic-errors
extern struct Pair { int x; int y; } item;
static struct Pair item; //! error
