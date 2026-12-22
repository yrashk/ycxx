// N3220 4p6. The GNU nothrow extension does not take an argument.
extern int read_count(void) __attribute__((__nothrow__(1))); //! error
