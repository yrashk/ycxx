// N3096 6.6 and 6.7.10. An incomplete array cannot supply its size.
extern int source[];
static int sizes[] = {sizeof source}; //! error
