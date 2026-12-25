// N3096 6.2.7. A pointer object cannot be redeclared as an array.
int *p;
extern int p[3]; //! error
