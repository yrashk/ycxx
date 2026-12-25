// N3096 6.7.6.2. A constant row width must be positive.
// FLAGS: -pedantic-errors
typedef int (*View)[0]; //! error
