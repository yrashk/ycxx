// GNU __nonnull__ needs an expression between successive separators.
int copy(int *, int *) __attribute__((__nonnull__(1,,2))); //! error:53
