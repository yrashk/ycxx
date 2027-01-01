// N3096 6.7.10. The last designator must name a member of the reselected structure.
struct Pair { int x; int y; };
union Slot { struct Pair pair; int code; };
static union Slot slot = {.pair = {11, 13}, .code = 17, .pair.code = 19};
//! error@4:63
