// [dcl.init.aggr]. Only the first union member takes positional initializers.
struct Pair { int x; int y; };
union Slot { Pair pair; int code; };
struct Frame { int head; Slot slot; int tail; };
static Frame frame = {11, 13, 17, 19, 23}; //! error
