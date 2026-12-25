// N3096 6.7.6.2. The two complete array types have different bounds.
extern int *slots[2];
extern int *slots[3]; //! error:13
