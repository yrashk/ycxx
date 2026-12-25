// N3220 4p6. A second comma cannot supply the missing GNU attribute argument.
int copy_bytes(char *, int, const char *) __attribute__((nonnull(1,,3))); //! error:68
