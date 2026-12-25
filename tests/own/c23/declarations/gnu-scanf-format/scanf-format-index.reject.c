extern int grove_read(const char *pattern, ...)
    __attribute__((format(scanf, 2, 2))); //! error
// FLAGS: -Werror
