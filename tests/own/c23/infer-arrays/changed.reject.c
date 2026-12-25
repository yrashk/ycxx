// N3096 6.2.7 and 6.7.6.2p6. The intervening declaration retains the inferred size.
int data[] = {3, 7, 9};
extern int data[];
extern int data[4]; //! error:12
