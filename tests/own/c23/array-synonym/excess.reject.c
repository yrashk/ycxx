// N3096 6.7.10. The new name retains the initializer limit.
// FLAGS: -pedantic-errors
typedef int Row[2];
typedef Row Pair;
Pair a = {1, 2, 3}; //! error
