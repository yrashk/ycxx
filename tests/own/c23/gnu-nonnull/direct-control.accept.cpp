// [dcl.fct] and GNU attributes. A plain declaration can follow the annotated declaration.
int copy_bytes(char *, int, const char *) __attribute__((nonnull(1, 3)));
int copy_bytes(char *, int, const char *);
