// N3220 4p6 and 6.7.7.4p14. GNU nonnull counts the middle scalar in the parameter list.
int copy_bytes(char *, int, const char *) __attribute__((nonnull(1, 3)));
int copy_bytes(char *, int, const char *);
