// N3096 6.7, 6.7.6.2 and 6.7.10. Two declarators define the same object.
// FLAGS: -pedantic-errors
struct Pair { int x; int y; } item = {11, 13}, item = {17, 19};
//! error@3:48
