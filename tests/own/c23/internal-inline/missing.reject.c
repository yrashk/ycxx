// N3096 6.9. An unreachable call still requires a definition.
// Keep the declaration and use on one line since either can anchor the diagnostic.
static inline int missing(int); int check(void) { if (0) return missing(3); return 0; } //! error
