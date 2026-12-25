// N3096 6.7.10. The earlier declaration limits the initializer to two elements.
extern int values[2];
int values[] = {2 * 3, 1 + 2, 4 + 5}; //! error
