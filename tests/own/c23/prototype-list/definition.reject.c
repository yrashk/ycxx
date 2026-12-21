// N3096 6.9.1. A function body cannot complete a list of declarators.
int f(void), g(void) { return 1; } //! error
