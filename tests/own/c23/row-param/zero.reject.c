// N3096 6.7.6.2. The pointed-to array must have a positive fixed bound.
// FLAGS: -pedantic-errors
int fetch(int (*)[0]); //! error
