// N3096 6.7.10. The converted matrix points to a wider row.
int data[2][3];
int (*p)[2] = data; //! error
