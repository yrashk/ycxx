// [dcl.link] and [except.spec]. Repeat GNU nothrow while omitting GNU noreturn.
extern "C" {
    void report(const char *file, unsigned int line) __attribute__((__nothrow__)) __attribute__((__noreturn__));
    void report(const char *, unsigned int) __attribute__((__nothrow__));
}
