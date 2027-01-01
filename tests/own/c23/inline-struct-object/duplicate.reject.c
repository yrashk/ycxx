// N3096 6.7.2.1 and 6.7.10. Only one initialized definition is permitted.
// FLAGS: -pedantic-errors
struct Pair { int x; int y; } item = {11, 13};
struct Pair item = {17, 19};
//! error@4:13
