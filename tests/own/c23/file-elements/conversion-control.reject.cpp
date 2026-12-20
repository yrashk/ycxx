// [dcl.init.list]. Conversion of 256 to bool is narrowing.
// FLAGS: -pedantic-errors
bool flags[2] = {256, 0}; //! error
