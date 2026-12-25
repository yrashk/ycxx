// N3096 §§6.7p4, 6.7.6.3p14. Distinct pointee types in two prototypes.
int *element(void);
unsigned int *element(void); //! error@3:15
