// N3096 6.5.3.4p1. Only the later declaration gives the array a bound.
extern int data[];
int bytes = sizeof data; //! error:20
int data[3];
