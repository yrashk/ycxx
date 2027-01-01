// [class.pre] and [dcl.init.aggr]. Only one initialized definition is permitted.
// FLAGS: -pedantic-errors
struct Pair { int x; int y; } item = {11, 13};
struct Pair item = {17, 19}; //! error
