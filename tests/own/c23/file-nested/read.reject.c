// N3096 6.6. Reading a stored pointer is not an address constant.
int *slot;
int **first = &slot;
int **second = first; //! error
