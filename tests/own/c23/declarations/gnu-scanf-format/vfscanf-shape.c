typedef struct copper_stream copper_stream;
typedef __builtin_va_list copper_args;
extern int copper_read(copper_stream *restrict stream, const char *restrict pattern,
                       copper_args args)
    __attribute__((__format__(__scanf__, 2, 0)))
    __attribute__((__warn_unused_result__)) __attribute__((__nonnull__(1)));
