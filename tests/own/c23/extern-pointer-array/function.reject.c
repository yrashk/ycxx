// N3096 6.7. The function and array names share the ordinary identifier namespace.
int lookup(void);
extern int *lookup[2]; //! error:13
