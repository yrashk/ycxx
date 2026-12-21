// N3096 6.6. A comma that executes is not an integer constant expression.
// FLAGS: -pedantic-errors
static_assert(((void)0, 1)); //! error
