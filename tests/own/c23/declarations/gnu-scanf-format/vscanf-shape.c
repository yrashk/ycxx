typedef __builtin_va_list dune_args;
extern int dune_read(const char *restrict pattern, dune_args args)
    __attribute__((format(scanf, 1, 0), warn_unused_result));
