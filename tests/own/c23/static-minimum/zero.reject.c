// N3096 6.7.6.2. A constant size must be positive.
// FLAGS: -pedantic-errors
int inspect(int a[static 0]); //! error
