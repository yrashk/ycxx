// N3096 6.7.6.3p14 and 6.10. The GNU suffixes preserve the ordinary parameter types.
#define NO_THROW __attribute__((__nothrow__))
#define NO_RETURN __attribute__((__noreturn__))
extern void report(const char *file, unsigned int line) NO_THROW NO_RETURN;
extern void report(const char *, unsigned int);
extern int halt(int status) __attribute__((nothrow, noreturn()));
extern int halt(int);
