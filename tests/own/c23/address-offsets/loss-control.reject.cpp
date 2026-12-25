// [conv.qual]. Array elements remain const after addition.
static const int row[3] = {1, 2, 3};
int *next = row + 1; //! error
