// [class.union] and [dcl.init.aggr]. Only the first member takes a positional initializer.
// FLAGS: -pedantic-errors
union Slot { int x; int y; } item = {11, 13}; //! error
