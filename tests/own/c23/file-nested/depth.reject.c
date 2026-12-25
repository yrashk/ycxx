// N3096 6.2.7. The declarations disagree on the number of indirections.
int **slot;
extern int *slot; //! error
