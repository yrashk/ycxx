// N3096 6.5.3.4p1. The later complete type is unavailable at the sizeof.
extern int row[];
int data[sizeof row]; //! error
extern int row[2];
