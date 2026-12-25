// N3096 6.2.7. The result types differ in the qualification of the pointer object.
int **address(void);
int *const *address(void); //! error
