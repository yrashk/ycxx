// N3096 6.5.3.2. An enumeration constant does not designate an object.
// FLAGS: -pedantic-errors
typedef int (*Action)(int);
enum Value { Zero = 0, One = 1 };
Action table[2] = { 0, &Zero }; //! error
