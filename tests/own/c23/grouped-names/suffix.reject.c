// N3220 4p6 and 6.7.7.4p14. The GNU suffix cannot mask a change in arity.
int sample(int);
int (sample)(void) __attribute__((__nothrow__)); //! error:6
