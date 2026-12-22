// N3220 6.7.1p5 and 6.7.7.4p14. GNU nonnull cannot reconcile distinct pointee types.
int consume(int *) __attribute__((nonnull(1)));
int consume(long *); //! error:5
