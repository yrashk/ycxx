// GNU nonnull needs an expression before the first separator.
int copy(int *, int *) __attribute__((nonnull(,1))); //! error:47
