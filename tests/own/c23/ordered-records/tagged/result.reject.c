// N3096 6.7 and 6.7.6.3. Identical members cannot repair a different result tag.
struct Pair { int x; int y; };
struct Other { int x; int y; };
struct Pair exchange(struct Pair);
struct Other exchange(struct Pair);
//! error@5:14
