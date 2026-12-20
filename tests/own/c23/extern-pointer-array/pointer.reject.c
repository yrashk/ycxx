// N3096 6.2.7. The array element itself must retain volatile qualification.
extern int *volatile slots[2];
extern int *slots[2]; //! error:13
