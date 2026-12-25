// N3096 6.5.1p2. A skipped expression still needs a visible declaration.
static_assert(1 || missing_value); //! error
