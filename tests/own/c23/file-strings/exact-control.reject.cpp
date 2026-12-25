// [dcl.init.string]. C++ requires space for the final null character.
// FLAGS: -pedantic-errors
static signed char tag[2] = "xy"; //! error
