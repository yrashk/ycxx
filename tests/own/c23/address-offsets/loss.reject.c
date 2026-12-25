// N3096 6.5.16.1 and 6.7.10. Addition preserves the element qualifier.
static const int row[3] = {1, 2, 3};
int *next = row + 1; //! error
