// N3096 6.7, 6.7.6.2 and 6.7.10. The third initializer exceeds the array bound.
// FLAGS: -pedantic-errors
struct Pair { int x; int y; } items[2] = {{1, 2}, {3, 4}, {5, 6}};
//! error@3:59
