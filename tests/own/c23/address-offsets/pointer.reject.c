// N3096 6.6 and 6.7.10. Reading an initialized pointer is not an address constant.
int row[3];
int *base = row;
int *next = base + 1; //! error
