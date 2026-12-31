// [dcl.init.aggr]. C++ does not allow two explicit variant initializers.
// FLAGS: -pedantic-errors
union Pair { int left; int other; };
Pair item = {.left = 11, .other = 13}; //! error
