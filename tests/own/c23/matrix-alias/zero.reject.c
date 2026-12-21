// N3096 6.7.6.2. Both constant bounds must be positive.
// FLAGS: -pedantic-errors
typedef int Grid[2][0]; //! error
