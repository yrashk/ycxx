// N3096 4p6. GNU noreturn takes no argument.
extern void stop_now(int) __attribute__((noreturn(1))); //! error
