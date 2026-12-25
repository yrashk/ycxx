// [dcl.init.list]. The conversion to bool is narrowing.
// FLAGS: -pedantic-errors
bool active = {256}; //! error
