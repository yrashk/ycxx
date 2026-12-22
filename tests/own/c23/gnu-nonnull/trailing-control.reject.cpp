// [dcl.fct] and GNU attributes. The last argument is missing.
int use(int *) __attribute__((nonnull(1,))); //! error:41
