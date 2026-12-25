// N3096 6.6 and 6.7.10. Reading a pointer object is not an address constant.
int *source = {};
int *copy = source; //! error
