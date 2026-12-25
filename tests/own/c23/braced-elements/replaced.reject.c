// N3096 6.7.10. Overriding a scalar does not make an excess value valid.
// FLAGS: -pedantic-errors
static int row[3] = {[1] = {3, 5}, [1] = {7}}; //! error:32
