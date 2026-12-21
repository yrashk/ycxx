// N3096 6.7.6.2. A fixed bound must be positive.
// FLAGS: -pedantic-errors
extern int (*p)[0]; //! error
