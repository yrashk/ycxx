// N3096 6.7, 6.7.6.2 and 6.7.10. The row index equals the bound.
// FLAGS: -pedantic-errors
struct Pair { int x; int y; } items[2] = {[2].x = 7};
//! error@3:44
