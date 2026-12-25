typedef struct spruce_stream spruce_stream;
typedef __builtin_va_list spruce_args;
extern int spruce_read(spruce_stream *restrict stream, const char *restrict pattern, spruce_args args)
    __asm__("" "spruce_stdio_read") __attribute__((__format__(__scanf__, 2, 0), __nonnull__(1)));
