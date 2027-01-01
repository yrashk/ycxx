// N3096 6.7.10. The second union member does not consume a positional initializer.
// FLAGS: -pedantic-errors
struct Pair { int x; int y; };
union Slot { struct Pair pair; int code; };
struct Frame { int head; union Slot slot; int tail; };
static struct Frame frame = {11, 13, 17, 19, 23};
//! error@6:46
