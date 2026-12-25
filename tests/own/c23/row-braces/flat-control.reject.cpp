// [dcl.init.aggr]. The declared shape limits the element count.
// FLAGS: -pedantic-errors
int rows[2][2] = {1, 2, 3, 4, 5}; //! error
