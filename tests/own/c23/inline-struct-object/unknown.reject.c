// N3096 6.7.2.1 and 6.7.10. The designator must name a member.
// FLAGS: -pedantic-errors
struct Pair { int x; int y; } item = {.z = 13};
//! error@3:40
