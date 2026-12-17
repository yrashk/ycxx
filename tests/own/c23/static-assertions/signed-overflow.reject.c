// N3096 6.6p4 and 6.7.11p3. The selected targets have 32-bit int.
// FLAGS: -pedantic-errors
static_assert(2147483647 + 1); //! error
