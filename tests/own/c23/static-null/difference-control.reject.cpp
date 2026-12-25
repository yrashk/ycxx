// [conv.ptr]. The expression evaluates to zero but is not a zero literal.
// FLAGS: -pedantic-errors
static int *p = 9 - 9; //! error
