// N3096 6.7.10. Four scalars fill the whole matrix.
// FLAGS: -pedantic-errors
int table[2][2] = {1, 2, 3, 4, 5}; //! error
