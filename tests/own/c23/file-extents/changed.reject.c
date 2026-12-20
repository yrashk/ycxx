// N3096 6.2.7 and 6.7.6.2p6. The omission does not erase the earlier bound.
extern int slots[1 + 2];
extern int slots[];
int slots[2 + 2]; //! error:5
