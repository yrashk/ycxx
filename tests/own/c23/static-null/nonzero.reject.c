// N3096 6.3.2.3. An implicit integer conversion requires a null pointer constant.
static int *p = {3 - 2}; //! error
