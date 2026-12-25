// N3096 6.7p4 and 6.7.6.3p14. A GNU noreturn declaration still fixes the result type.
extern int stop_now(int) __attribute__((__noreturn__));
extern void stop_now(int); //! error:13
