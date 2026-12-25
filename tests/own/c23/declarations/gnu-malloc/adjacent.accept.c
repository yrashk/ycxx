// N3220 4p6 and 6.10.5. The marker and its enclosing GNU suffix have distinct spelling sites.
#define FRESH __malloc__
#define APPLY(marker) __attribute__((marker))
extern char *copy_slice(const char *source, unsigned long length)
    __attribute__((nothrow)) APPLY(FRESH) __attribute__((nonnull(1)));
