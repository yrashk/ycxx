// GNU malloc, GCC Common Function Attributes. The adjacent attributes share one list.
extern char *duplicate_text(const char *source)
    __attribute__((__nothrow__, __malloc__, __nonnull__(1)));
extern char *duplicate_text(const char *);
extern void *reserve_bytes(unsigned long size) __attribute__((malloc));
