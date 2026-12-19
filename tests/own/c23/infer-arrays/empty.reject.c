// N3096 6.7.10p4. An earlier incomplete declaration supplies no bound.
extern int data[];
int data[] = {}; //! error[gcc]:5 //! error[clang]:14 //! error[ycxx]:14
