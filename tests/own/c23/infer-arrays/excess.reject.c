// N3096 6.7.10p3. The earlier complete bound prevents inference.
extern int data[1];
int data[] = {3, 7}; //! error:18
