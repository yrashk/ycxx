// GNU attribute syntax. Neither spelling supplies a deallocator argument.
extern void *new_buffer(unsigned long) __attribute__((malloc()));
extern char *new_string(void) __attribute__((__malloc__()));
