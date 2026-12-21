// N3096 6.7.6.2. The new dimension requires a positive constant bound.
// FLAGS: -pedantic-errors
typedef int Row[2];
typedef Row Grid[0]; //! error
