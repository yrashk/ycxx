// [dcl.array]. The bound must be positive before parameter adjustment.
// FLAGS: -pedantic-errors
int inspect(int values[3 - 3]); //! error
