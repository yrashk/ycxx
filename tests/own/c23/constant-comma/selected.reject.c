// N3096 6.6p3. The comma is evaluated and its result would make the assertion true.
static_assert(1 ? 1, 2 : 13); //! error
