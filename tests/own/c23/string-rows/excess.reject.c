// N3096 6.7.10. Padding in an earlier row cannot hold another string.
// FLAGS: -pedantic-errors
static char names[2][4] = {"a", "b", "c"}; //! error
