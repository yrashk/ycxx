// N3096 6.7.2.1, 6.7.2.3 and 6.7.10. The two unnamed structures are distinct types.
// FLAGS: -pedantic-errors
struct { int x; } item = {11};
extern struct { int x; } item;
//! error@4:26
