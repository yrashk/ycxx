// N3096 6.2.7. A pointer and an array of pointers are different object types.
extern int *slot;
extern int *slot[2]; //! error:13
