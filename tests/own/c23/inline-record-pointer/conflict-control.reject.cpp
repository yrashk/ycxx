// [dcl.ptr] and [basic.start.static]. The later pointer type conflicts with the definition.
// FLAGS: -pedantic-errors
struct Pair { int x; int y; } *item;
extern int *item; //! error
