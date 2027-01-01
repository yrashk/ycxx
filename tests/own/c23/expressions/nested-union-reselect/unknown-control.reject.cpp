// [dcl.init.aggr]. Name the invalid field directly in the final pair initializer.
struct Pair { int x; int y; };
union Slot { Pair pair; int code; };
static Slot slot = {{.code = 19}}; //! error
