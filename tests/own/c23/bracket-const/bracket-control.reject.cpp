// [dcl.array]. C++ does not permit a qualifier inside the brackets.
// FLAGS: -pedantic-errors
int inspect(int values[const 2]); //! error
