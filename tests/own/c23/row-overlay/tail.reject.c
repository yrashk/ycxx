// N3096 6.7.10. No positional element follows the last cell.
// FLAGS: -pedantic-errors
static int table[2][3] = {[1][2] = 4, 5}; //! error
