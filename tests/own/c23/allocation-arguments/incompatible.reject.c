// N3096 6.5.2.2. Equal layouts do not make these pointer arguments compatible.
// FLAGS: -pedantic-errors
struct Pair { int x; int y; };
struct Other { int x; int y; };
struct Pair *slot;
void release(struct Other *);
void bad(void) { release(slot); }
//! error@7:26
