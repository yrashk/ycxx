// N3096 6.3.2.3p3 and 6.5.16.1. A nonzero enumerator is not a null pointer constant.
// FLAGS: -pedantic-errors
typedef int (*Action)(int);
enum Value { Zero = 0, One = 1 };
Action table[2] = { 0, One }; //! error:24
