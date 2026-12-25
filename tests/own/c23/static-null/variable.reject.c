// N3096 6.6. Reading a null pointer object does not form an address constant.
int *source = nullptr;
int *copy = source; //! error
