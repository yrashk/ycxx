// N3096 6.7.10. An excess element cannot escape its enclosing plane.
// FLAGS: -pedantic-errors
static int cube[2][2][2] = {{1, 2, 3, 4, 5}, 6}; //! error
